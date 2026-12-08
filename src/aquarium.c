/*
 * aquarium.c — akvarium mantiqi: yangi snapshot'ni baliqlar bilan solishtirish
 * (yangi / tugagan jarayonlar), jarayonlar oilasini topish, ekranga chiqadigan
 * baliqlarni tanlash va bezaklar (pufakchalar, o'tlar, qum) "fizikasi".
 */
#include "aquarium.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* [min, max] oralig'idagi tasodifiy float */
static float rand_range(float min, float max)
{
    return min + (max - min) * ((float)rand() / (float)RAND_MAX);
}

/* Akvariumni bo'sh holatda tayyorlaydi */
void aquarium_init(aquarium_t *aq, const config_t *cfg)
{
    memset(aq, 0, sizeof(*aq));
    aq->cfg = cfg;
    eventlog_init(&aq->log);
}

/* Akvarium ajratgan hamma xotirani bo'shatadi */
void aquarium_free(aquarium_t *aq)
{
    free(aq->fish);
    free(aq->sand);
    proc_list_free(&aq->procs);
    aq->fish = NULL;
    aq->sand = NULL;
    aq->fish_count = aq->fish_capacity = 0;
}

/* Baliqlar suza oladigan maydon: suv yuzasidan (0-qator) pastda, qumdan yuqorida */
void aquarium_swim_area(const aquarium_t *aq, swim_area_t *area)
{
    area->width  = aq->width;
    area->top    = 1.0f;
    area->bottom = (float)(aq->height - SAND_ROWS - 1);
    area->depth_lo_kb = aq->depth_lo_kb ? aq->depth_lo_kb : DEPTH_MIN_KB;
    area->depth_hi_kb = aq->depth_hi_kb ? aq->depth_hi_kb : DEPTH_MAX_KB;
}

/* Chuqurlik shkalasini ekrandagi baliqlarga moslaydi: eng kichik RSS — tepada,
 * eng kattasi — tubda (logarifmik). Oraliq sezilarli o'zgarsa, baliqlar yangi
 * chuqurlikka silliq suzib o'tadi (wander_timer = 0 — darhol yangi manzil). */
static void update_depth_range(aquarium_t *aq, const proc_list_t *list, const char *visible)
{
    unsigned long lo = 0, hi = 0;
    float         ratio, old_lo, old_hi;

    for (int i = 0; i < list->count; i++) {
        unsigned long rss = list->items[i].rss_kb;

        if (!visible[i] || rss == 0)
            continue;
        if (lo == 0 || rss < lo) lo = rss;
        if (rss > hi) hi = rss;
    }
    if (lo == 0)
        return;                                         /* ekranda baliq yo'q */
    lo = (unsigned long)(lo * 0.8f);                    /* chekkalarda ozgina joy */
    hi = (unsigned long)(hi * 1.25f);
    ratio = (float)hi / (float)(lo ? lo : 1);
    if (ratio < DEPTH_MIN_RATIO) {                      /* juda tor — o'rtasidan kengaytiramiz */
        float grow = sqrtf(DEPTH_MIN_RATIO / ratio);

        lo = (unsigned long)(lo / grow);
        hi = (unsigned long)(hi * grow);
    }
    if (lo < 1)
        lo = 1;
    /* Oz o'zgarishga e'tibor bermaymiz (25% dan kam) — baliqlar behuda tebranmasin */
    old_lo = (float)(aq->depth_lo_kb ? aq->depth_lo_kb : 1);
    old_hi = (float)(aq->depth_hi_kb ? aq->depth_hi_kb : 1);
    if (aq->depth_lo_kb && fabsf(log10f(lo / old_lo)) < 0.1f && fabsf(log10f(hi / old_hi)) < 0.1f)
        return;
    aq->depth_lo_kb = lo;
    aq->depth_hi_kb = hi;
    for (int i = 0; i < aq->fish_count; i++)
        aq->fish[i].wander_timer = 0.0f;
}

/* To'lqin kuchi qanday bo'lishi kerak: butun tizim CPU'si, 0..1 */
static float target_storm(const aquarium_t *aq)
{
    float k = (float)(aq->cpu_total / STORM_FULL_CPU);

    return k > 1.0f ? 1.0f : k;
}

/* To'lqin kuchini yangi qiymatga silliq yaqinlashtiradi (sakramasin) */
static void update_water_state(aquarium_t *aq, float dt)
{
    float b = dt / STORM_LERP_TIME;

    aq->storm += (target_storm(aq) - aq->storm) * (b > 1.0f ? 1.0f : b);
}

/* ---------------------------- Bezaklar ---------------------------- */

/* Qumni bir marta tasodifiy generatsiya qiladi (keyin o'zgarmaydi) */
static void generate_sand(aquarium_t *aq)
{
    free(aq->sand);
    aq->sand = malloc((size_t)aq->width * SAND_ROWS);
    if (aq->sand == NULL)
        return;
    for (int x = 0; x < aq->width; x++) {
        int r = rand() % 100;

        /* Yuqori qator: mayda qum, ba'zan tosh va chig'anoq */
        if (r < 3)       aq->sand[x] = SAND_ROCK;
        else if (r < 5)  aq->sand[x] = SAND_SHELL;
        else if (r < 40) aq->sand[x] = SAND_LIGHT;
        else if (r < 70) aq->sand[x] = SAND_DOT;
        else             aq->sand[x] = SAND_COLON;
        /* Pastki qator: zichroq, to'qroq qum */
        aq->sand[aq->width + x] = (rand() % 100 < 65) ? SAND_DARK : SAND_LIGHT;
    }
}

/* 3–5 ta suv o'tini qum bo'ylab teng tarqatib joylashtiradi */
static void generate_plants(aquarium_t *aq)
{
    int water_rows = aq->height - SAND_ROWS - 1;
    int max_h = water_rows / 2 < PLANT_MAX_HEIGHT ? water_rows / 2 : PLANT_MAX_HEIGHT;
    int segment;

    aq->plant_count = PLANT_MIN + rand() % (PLANT_MAX - PLANT_MIN + 1);
    segment = aq->width / aq->plant_count;
    for (int i = 0; i < aq->plant_count; i++) {
        plant_t *p = &aq->plants[i];

        p->x      = i * segment + 2 + rand() % (segment > 4 ? segment - 4 : 1);
        p->height = max_h > 3 ? 3 + rand() % (max_h - 2) : max_h;
        p->phase  = rand_range(0.0f, 6.28f);
        p->tone   = i % 2;
    }
}

/* Terminal o'lchami o'zgarganda: bezaklar qayta yaratiladi, baliqlar chegaraga siqiladi */
void aquarium_resize(aquarium_t *aq, int width, int height)
{
    swim_area_t area;

    aq->width  = width;
    aq->height = height;
    generate_sand(aq);
    generate_plants(aq);
    aq->bubble_count = 0;

    aquarium_swim_area(aq, &area);
    for (int i = 0; i < aq->fish_count; i++) {
        fish_t *f = &aq->fish[i];
        float   max_x = (float)(width - fish_width(f));
        float   max_y = area.bottom - fish_height(f) + 1;

        if (f->x > max_x) f->x = max_x;
        if (f->x < 0.0f && f->mode != FISH_ENTERING) f->x = 0.0f;
        if (f->base_y > max_y) f->base_y = f->target_y = max_y;
        if (f->y > max_y) f->y = max_y;
    }
}

/* ---------------------------- Jarayonlar ---------------------------- */

/* qsort/bsearch uchun: PID bo'yicha solishtirish */
static int compare_pid(const void *a, const void *b)
{
    const proc_info_t *pa = a;
    const proc_info_t *pb = b;

    return (pa->pid > pb->pid) - (pa->pid < pb->pid);
}

/* PID bo'yicha jarayonni topadi (ro'yxat saralangan — ikkilik qidiruv) */
static const proc_info_t *find_in_list(const proc_list_t *list, int pid)
{
    proc_info_t key;

    key.pid = pid;
    if (list->count == 0)
        return NULL;
    return bsearch(&key, list->items, list->count, sizeof(proc_info_t), compare_pid);
}

/* Oxirgi snapshot'dan PID bo'yicha jarayonni topadi */
const proc_info_t *aquarium_find_proc(const aquarium_t *aq, int pid)
{
    return find_in_list(&aq->procs, pid);
}

/* "Ildiz" jarayonmi: PID 0/1/2 (init, kthreadd) yoki otasi allaqachon yo'q
 * (Windows'da explorer.exe kabi — uni ishga tushirgan jarayon tugagan) */
static int is_root(const proc_list_t *list, const proc_info_t *p)
{
    return p->pid <= 2 || p->ppid == p->pid || find_in_list(list, p->ppid) == NULL;
}

/* Oila boshini topadi: PPID zanjiri bo'ylab ildizgacha ko'tarilib, ildizdan
 * oldingi ajdod. Masalan, brauzerning hamma bolalari bitta oila (bitta rang). */
static int family_head(const proc_list_t *list, const proc_info_t *p)
{
    const proc_info_t *cur = p;

    for (int depth = 0; depth < MAX_FAMILY_DEPTH; depth++) {
        const proc_info_t *parent;

        if (is_root(list, cur))
            return cur->pid;
        parent = find_in_list(list, cur->ppid);
        if (is_root(list, parent))
            return cur->pid;
        cur = parent;
    }
    return cur->pid;   /* zanjir juda uzun yoki siklik (PID qayta ishlatilgan) */
}

/* Oila boshi PID'idan rang indeksi (Knuth multiplikativ hash) */
static int family_color(int head_pid)
{
    unsigned int h = (unsigned int)head_pid * 2654435761u;

    return (int)((h >> 16) % FAMILY_COLORS);
}

/* Katta-kichik harfni farqlamasdan qism-satr qidirish */
static int contains_nocase(const char *text, const char *pattern)
{
    size_t n = strlen(pattern);

    for (; *text; text++) {
        size_t i = 0;

        while (i < n && text[i] &&
               tolower((unsigned char)text[i]) == tolower((unsigned char)pattern[i]))
            i++;
        if (i == n)
            return 1;
    }
    return n == 0;
}

/* Jarayon filtrlardan o'tadimi (kernel, faqat meniki, nom bo'yicha) */
static int passes_filter(const config_t *cfg, const proc_info_t *p)
{
    if (!cfg->show_kernel && p->is_kernel)
        return 0;
    if (cfg->only_mine && !p->is_mine)
        return 0;
    if (cfg->filter[0] != '\0' && !contains_nocase(p->name, cfg->filter))
        return 0;
    return 1;
}

/* qsort uchun: kattasi oldinda (RSS bo'yicha) */
static int compare_rss_desc(const void *a, const void *b)
{
    const proc_info_t *pa = *(const proc_info_t *const *)a;
    const proc_info_t *pb = *(const proc_info_t *const *)b;

    return (pa->rss_kb < pb->rss_kb) - (pa->rss_kb > pb->rss_kb);
}

/* qsort uchun: kattasi oldinda (CPU bo'yicha, teng bo'lsa RSS bo'yicha) */
static int compare_cpu_desc(const void *a, const void *b)
{
    const proc_info_t *pa = *(const proc_info_t *const *)a;
    const proc_info_t *pb = *(const proc_info_t *const *)b;

    if (pa->cpu_percent != pb->cpu_percent)
        return (pa->cpu_percent < pb->cpu_percent) - (pa->cpu_percent > pb->cpu_percent);
    return compare_rss_desc(a, b);
}

/* Jarayon oldingi snapshot'da yo'q edimi (haqiqatan yangi — fork/exec).
 * Filtr o'zgarib ekranga qaytgan eski jarayon yangi hisoblanmaydi. */
static int is_new_process(const aquarium_t *aq, const proc_info_t *p)
{
    const proc_info_t *old = find_in_list(&aq->procs, p->pid);

    return aq->synced && (old == NULL || strcmp(old->name, p->name) != 0);
}

/* Bu PID'ning baliqi akvariumga "yangi" bo'lib kirganmi (yashil belgi bilan).
 * Bunday mehmon baliq jarayon tirik ekan ekranda qoladi — kichik bo'lsa ham.
 * Aks holda fork() qilingan bolalar 5 s dan keyin top-N dan tushib, to'da
 * va ota-bola chiziqlari yo'qolib qolardi. */
static int has_new_mark(const aquarium_t *aq, int pid)
{
    for (int i = 0; i < aq->fish_count; i++)
        if (aq->fish[i].info.pid == pid && aq->fish[i].was_new)
            return 1;
    return 0;
}

/* Ekranga chiqadigan jarayonlarni belgilaydi: filtrdan o'tganlar ichidan
 * saralash bo'yicha eng kattalari, ko'pi bilan max_fish ta. Bundan tashqari
 * yangi jarayonlar (ko'pi bilan NEW_EXTRA_MAX ta) kichik bo'lsa ham belgi
 * davomida ko'rsatiladi — aks holda mayda yangi jarayon umuman ko'rinmasdi.
 * visible[i] = 1 — list->items[i] ekranda. Qaytaradi: ko'rinadiganlar soni. */
static int choose_visible(const aquarium_t *aq, const proc_list_t *list, char *visible)
{
    const proc_info_t **cand = malloc(sizeof(*cand) * (list->count ? list->count : 1));
    int n = 0, shown;

    memset(visible, 0, (size_t)list->count);
    if (cand == NULL)
        return 0;
    for (int i = 0; i < list->count; i++)
        if (passes_filter(aq->cfg, &list->items[i]))
            cand[n++] = &list->items[i];
    qsort(cand, n, sizeof(*cand),
          aq->cfg->sort_mode == SORT_BY_CPU ? compare_cpu_desc : compare_rss_desc);

    shown = n < aq->cfg->max_fish ? n : aq->cfg->max_fish;
    for (int i = 0; i < shown; i++)
        visible[cand[i] - list->items] = 1;
    int extra = 0;
    for (int i = shown; i < n && extra < NEW_EXTRA_MAX; i++)
        if (is_new_process(aq, cand[i]) || has_new_mark(aq, cand[i]->pid)) {
            visible[cand[i] - list->items] = 1;
            extra++;
        }
    /* Tanlangan baliqning otasi va bolalari ham (ko'pi bilan FAMILY_EXTRA_MAX ta)
     * ko'rsatiladi — ota-bola chiziqlari hammasiga borsin va to'da to'liq bo'lsin */
    int family = 0;
    const proc_info_t *sel = aq->selected_pid ? find_in_list(list, aq->selected_pid) : NULL;
    for (int i = shown; sel != NULL && i < n && family < FAMILY_EXTRA_MAX; i++)
        if (!visible[cand[i] - list->items] &&
            (cand[i]->pid == sel->ppid || cand[i]->ppid == sel->pid)) {
            visible[cand[i] - list->items] = 1;
            family++;
        }
    free(cand);
    shown = 0;
    for (int i = 0; i < list->count; i++)
        shown += visible[i];
    return shown;
}

/* Eski va yangi ro'yxatni solishtirib, jurnalga "yangi"/"tugadi" yozadi.
 * Ikkala ro'yxat PID bo'yicha saralangan, shuning uchun bitta o'tish yetadi.
 * Kalit — PID + nom (PID qayta ishlatilishi mumkin). */
static void log_changes(aquarium_t *aq, const proc_list_t *old, const proc_list_t *now)
{
    int i = 0, j = 0;

    while (i < old->count || j < now->count) {
        const proc_info_t *o = i < old->count ? &old->items[i] : NULL;
        const proc_info_t *n = j < now->count ? &now->items[j] : NULL;

        if (o && n && o->pid == n->pid && strcmp(o->name, n->name) == 0) {
            i++; j++;                                   /* o'zgarmagan */
        } else if (o && (!n || o->pid <= n->pid)) {
            if (aq->cfg->show_kernel || !o->is_kernel)
                eventlog_add(&aq->log, EV_EXIT, "tugadi: %s (PID %d)", o->name, o->pid);
            i++;
        } else {
            if (aq->cfg->show_kernel || !n->is_kernel)
                eventlog_add(&aq->log, EV_NEW, "yangi: %s (PID %d, ota: %d)",
                             n->name, n->pid, n->ppid);
            j++;
        }
    }
}

/* Ikki baliq to'rtburchagi (ustidagi yorliq qatori bilan) qancha ustma-ust tushadi */
static float overlap_area(const fish_t *a, const fish_t *b)
{
    float left   = a->x > b->x ? a->x : b->x;
    float right  = fminf(a->x + fish_width(a) + 1, b->x + fish_width(b) + 1);
    float top    = (a->y - 1) > (b->y - 1) ? (a->y - 1) : (b->y - 1);
    float bottom = fminf(a->y + fish_height(a), b->y + fish_height(b));

    if (right <= left || bottom <= top)
        return 0.0f;
    return (right - left) * (bottom - top);
}

/* Birinchi ochilishda baliqni bo'shroq joyga qo'yadi: bir nechta tasodifiy
 * nomzod ichidan boshqa baliqlar bilan eng kam ustma-ust tushadiganini tanlaydi */
static void place_in_free_spot(aquarium_t *aq, fish_t *f, const swim_area_t *area)
{
    float best_x = f->x, best_y = f->y, best_cost = -1.0f;

    for (int attempt = 0; attempt < PLACE_ATTEMPTS; attempt++) {
        float cost = 0.0f;

        /* Chuqurlik RAM bo'yicha aniqlangan — faqat gorizontal joy tanlanadi */
        f->x = rand_range(0.0f, (float)(area->width - fish_width(f)));
        f->y = fish_depth_y(f, area);
        for (int i = 0; i < aq->fish_count; i++)
            if (&aq->fish[i] != f)
                cost += overlap_area(f, &aq->fish[i]);
        if (best_cost < 0.0f || cost < best_cost) {
            best_cost = cost;
            best_x = f->x;
            best_y = f->y;
        }
    }
    f->x = best_x;
    f->y = f->base_y = f->target_y = best_y;
}

/* Kirib kelayotgan bola baliq ekrandagi otasining yoniga suzib boradi —
 * fork() natijasi darhol ota yonida ko'rinsin va to'da tez yig'ilsin.
 * Ota ham hali suzib kirayotgan bo'lsa (ekran chetidan tashqarida) —
 * uning hozirgi joyi emas, manzili olinadi. */
static void aim_at_parent(const aquarium_t *aq, fish_t *f, const swim_area_t *area)
{
    for (int i = 0; i < aq->fish_count; i++) {
        const fish_t *g = &aq->fish[i];

        if (g->info.pid == f->info.ppid && fish_is_selectable(g)) {
            float px = (g->mode == FISH_ENTERING) ? g->enter_target_x : g->x;
            float target = px + rand_range(-SHOAL_RADIUS, SHOAL_RADIUS);
            float max_x = (float)(area->width - fish_width(f));

            f->enter_target_x = target < 0.0f ? 0.0f : (target > max_x ? max_x : target);
            return;
        }
    }
}

/* Akvariumga yangi baliq qo'shadi; 0 = OK */
static int add_fish(aquarium_t *aq, const proc_list_t *list, const proc_info_t *p, int entering)
{
    swim_area_t area;
    int         head;

    if (aq->fish_count == aq->fish_capacity) {
        int     new_cap = aq->fish_capacity ? aq->fish_capacity * 2 : 64;
        fish_t *bigger  = realloc(aq->fish, sizeof(fish_t) * new_cap);

        if (bigger == NULL)
            return -1;
        aq->fish = bigger;
        aq->fish_capacity = new_cap;
    }
    aquarium_swim_area(aq, &area);
    head = family_head(list, p);
    fish_init(&aq->fish[aq->fish_count], p, family_color(head), head, &area, entering);
    if (!entering)
        place_in_free_spot(aq, &aq->fish[aq->fish_count], &area);
    if (is_new_process(aq, p))
        fish_mark_new(&aq->fish[aq->fish_count], &area);   /* ★ belgisi, 5 s */
    aq->fish_count++;
    return 0;
}

/* Mavjud baliqlarni yangi ro'yxat bilan yangilaydi.
 * has_fish[i] = 1 — list->items[i] uchun baliq allaqachon bor. */
static void update_existing_fish(aquarium_t *aq, const proc_list_t *list,
                                 const char *visible, char *has_fish)
{
    for (int k = 0; k < aq->fish_count; k++) {
        fish_t            *f = &aq->fish[k];
        const proc_info_t *p;
        int                idx;

        if (f->mode == FISH_DYING)
            continue;
        p = find_in_list(list, f->info.pid);
        if (p == NULL || strcmp(p->name, f->info.name) != 0) {
            fish_start_dying(f);                        /* jarayon tugadi */
            continue;
        }
        idx = (int)(p - list->items);
        if (!visible[idx]) {
            if (f->mode != FISH_LEAVING)
                fish_start_leaving(f);                  /* tirik, lekin ekrandan tushdi */
            continue;
        }
        if (f->mode == FISH_LEAVING)
            f->mode = FISH_SWIMMING;                    /* yana ekranga qaytdi */
        fish_set_info(f, p);
        f->family_pid = family_head(list, p);
        f->family = family_color(f->family_pid);
        has_fish[idx] = 1;
    }
}

/* Tizim bo'yicha umumiy ko'rsatkichlarni hisoblaydi (status qatori uchun) */
static void update_totals(aquarium_t *aq, const snapshot_t *snap)
{
    double sum = 0.0;

    for (int i = 0; i < snap->list.count; i++)
        sum += snap->list.items[i].cpu_percent;
    aq->total_count  = snap->list.count;
    aq->cpu_total    = sum / proc_cpu_count();   /* bitta yadro foizlari -> butun tizim */
    aq->mem_total_kb = snap->mem_total_kb;
    aq->mem_avail_kb = snap->mem_avail_kb;
}

/* Yangi snapshot'ni akvariumga qo'llaydi (TZ 4.1). snap->list egaligi akvariumga o'tadi. */
void aquarium_sync(aquarium_t *aq, snapshot_t *snap)
{
    proc_list_t *list = &snap->list;
    char        *visible = malloc((size_t)(list->count ? list->count : 1));
    char        *has_fish = calloc((size_t)(list->count ? list->count : 1), 1);
    swim_area_t  area;
    int          first_new;

    if (visible == NULL || has_fish == NULL) {
        free(visible);
        free(has_fish);
        snapshot_free(snap);
        return;
    }
    qsort(list->items, list->count, sizeof(proc_info_t), compare_pid);
    aq->visible_count = choose_visible(aq, list, visible);
    update_depth_range(aq, list, visible);
    if (aq->synced)
        log_changes(aq, &aq->procs, list);   /* birinchi marta jurnalga yozilmaydi */

    update_existing_fish(aq, list, visible, has_fish);
    first_new = aq->fish_count;
    for (int i = 0; i < list->count; i++)
        if (visible[i] && !has_fish[i])
            /* birinchi marta — tasodifiy joyda (intro bo'lsa — chetdan suzib kiradi) */
            add_fish(aq, list, &list->items[i], aq->synced || aq->enter_first);
    /* Hamma yangilar qo'shilgandan keyin: kirib kelayotgan bolalar otasi yoniga
     * yo'naltiriladi (ota ham shu snapshot'da paydo bo'lgan bo'lishi mumkin) */
    aquarium_swim_area(aq, &area);
    for (int i = first_new; i < aq->fish_count; i++)
        if (aq->fish[i].mode == FISH_ENTERING)
            aim_at_parent(aq, &aq->fish[i], &area);

    update_totals(aq, snap);
    proc_list_free(&aq->procs);
    aq->procs = *list;                        /* ro'yxat endi akvariumniki */
    memset(list, 0, sizeof(*list));
    aq->synced = 1;
    free(visible);
    free(has_fish);
}

/* PID bo'yicha baliqni topadi (yo'q bo'lsa NULL) */
fish_t *aquarium_find_fish(aquarium_t *aq, int pid)
{
    for (int i = 0; i < aq->fish_count; i++)
        if (aq->fish[i].info.pid == pid && aq->fish[i].mode != FISH_DYING)
            return &aq->fish[i];
    return NULL;
}

/* ---------------------------- Animatsiya ---------------------------- */

/* Yangi pufakcha qo'shadi (joy bo'lsa); fault = 1 — page fault pufakchasi */
static void spawn_bubble(aquarium_t *aq, float x, float y, int fault)
{
    bubble_t *b;

    if (aq->bubble_count >= MAX_BUBBLES || x < 0.0f || x >= aq->width)
        return;
    b = &aq->bubbles[aq->bubble_count++];
    b->x = x;
    b->y = y;
    b->start_y = y;
    b->speed = rand_range(BUBBLE_RISE_SPEED * 0.7f, BUBBLE_RISE_SPEED * 1.3f);
    b->phase = rand_range(0.0f, 6.28f);
    b->pop_timer = -1.0f;
    b->fault = fault;
}

/* Pufakchalarni ko'taradi, yuzada yoradi, tugaganlarini o'chiradi */
static void update_bubbles(aquarium_t *aq, float dt)
{
    int   kept = 0;
    float top = 1.0f;                                    /* yuzadan bitta pastda yoriladi */

    aq->bubble_timer -= dt;
    if (aq->bubble_timer <= 0.0f) {
        /* Pastdan tasodifiy joyda yangi pufakcha */
        spawn_bubble(aq, rand_range(0.0f, (float)aq->width - 1.0f),
                     (float)(aq->height - SAND_ROWS - 1), 0);
        aq->bubble_timer = rand_range(BUBBLE_SPAWN_TIME * 0.5f, BUBBLE_SPAWN_TIME * 1.5f);
    }
    for (int i = 0; i < aq->bubble_count; i++) {
        bubble_t *b = &aq->bubbles[i];

        if (b->pop_timer < 0.0f) {
            b->y -= b->speed * dt;
            b->phase += dt * 3.0f;
            if (b->y <= top) {         /* yuzaga yetdi — yoriladi */
                b->y = top;
                b->pop_timer = 0.0f;
            }
        } else {
            b->pop_timer += dt;
        }
        if (b->pop_timer < BUBBLE_POP_TIME)
            aq->bubbles[kept++] = *b;
    }
    aq->bubble_count = kept;
}

/* Kirib kelayotgan baliqlar ortidan pufakchalar izi */
static void spawn_trails(aquarium_t *aq, float dt)
{
    aq->trail_timer -= dt;
    if (aq->trail_timer > 0.0f)
        return;
    aq->trail_timer = BUBBLE_TRAIL_TIME;
    for (int i = 0; i < aq->fish_count; i++) {
        const fish_t *f = &aq->fish[i];
        float tail_x = f->dir > 0 ? f->x - 1.0f : f->x + fish_width(f);

        /* Iz faqat akvarium ichida va bufer to'lib qolmasligi uchun yarmigacha */
        if (f->mode == FISH_ENTERING && aq->bubble_count < MAX_BUBBLES / 2)
            spawn_bubble(aq, tail_x, f->y + fish_height(f) / 2, 0);
    }
}

/* Page fault pufakchalari: jarayon xotirada yo'q sahifaga murojaat qilsa (page fault),
 * kernel sahifani yuklaydi — baliq og'zidan sariq pufak chiqadi. Pufaklar soni
 * logarifmik: 100/s → 1 ta, 1000/s → 2 ta, 10 000/s → 3 ta pufak sekundiga. */
static void spawn_fault_bubbles(aquarium_t *aq, float dt)
{
    for (int i = 0; i < aq->fish_count; i++) {
        fish_t *f = &aq->fish[i];
        double  rate = f->info.faults_per_sec;
        float   per_sec, mouth_x;

        if (f->mode != FISH_SWIMMING || rate < FAULT_BUBBLE_MIN) {
            f->fault_timer = 0.0f;
            continue;
        }
        per_sec = (float)log10(rate / FAULT_BUBBLE_MIN) + 1.0f;
        if (per_sec > FAULT_BUBBLE_MAX)
            per_sec = FAULT_BUBBLE_MAX;
        f->fault_timer += per_sec * dt;
        if (f->fault_timer < 1.0f)
            continue;
        f->fault_timer -= 1.0f;
        mouth_x = f->dir > 0 ? f->x + fish_width(f) : f->x - 1.0f;   /* boshi oldida */
        spawn_bubble(aq, mouth_x, f->y + (fish_height(f) - 1) / 2.0f, 1);
    }
}

/* Butunlay yo'qolgan baliqlarni ro'yxatdan o'chiradi */
static void remove_gone_fish(aquarium_t *aq)
{
    int kept = 0;

    for (int i = 0; i < aq->fish_count; i++) {
        if (fish_is_gone(&aq->fish[i])) {
            if (aq->fish[i].info.pid == aq->selected_pid)
                aq->selected_pid = 0;
            continue;
        }
        aq->fish[kept++] = aq->fish[i];
    }
    aq->fish_count = kept;
}

/* Baliqning to'da yetakchisi: ekranda otasi (PPID) bo'lsa — ota; bo'lmasa
 * aka-ukalari (bir xil PPID) ichida eng ko'p RAM ishlatuvchisi.
 * n — to'dadagi baliqlar soni (aka-ukalar + ota). Yetakchi yo'q bo'lsa NULL. */
static const fish_t *shoal_leader(const aquarium_t *aq, const fish_t *f, int *n)
{
    const fish_t *parent = NULL, *biggest = NULL;

    *n = 0;
    for (int j = 0; j < aq->fish_count; j++) {
        const fish_t *g = &aq->fish[j];

        if (!fish_is_selectable(g))
            continue;
        if (g->info.pid == f->info.ppid && g != f) {
            parent = g;
            (*n)++;
        } else if (g->info.ppid == f->info.ppid) {      /* aka-uka (f ning o'zi ham) */
            (*n)++;
            if (biggest == NULL || g->info.rss_kb > biggest->info.rss_kb)
                biggest = g;
        }
    }
    return parent != NULL ? parent : biggest;
}

/* To'da: bolalar otasiga ergashib suzadi (fork() qilgan jarayon va uning bolalari
 * bitta to'da). Ota ekranda bo'lmasa — aka-ukalar eng kattasi atrofida yig'iladi.
 * Yetakchi o'zi erkin suzadi (yoki o'z otasiga ergashadi), boshqalar ikki qoidaga
 * bo'ysunadi:
 *   1) yetakchidan radiusdan uzoqlashib ketayotgan bo'lsa — orqaga buriladi;
 *   2) yetakchiga yaqin, lekin teskari tomonga suzayotgan bo'lsa — unga moslashadi.
 * Natijada to'da bir joyda, bir tomonga birga suzadi va yetakchi devorda
 * burilsa, to'da ham u bilan buriladi — jarayonlar daraxti (PPID) ko'rinadi.
 * Vertikal joy o'zgarmaydi: u RAM chuqurligi bo'yicha. */
static void steer_shoals(aquarium_t *aq)
{
    for (int i = 0; i < aq->fish_count; i++) {
        fish_t       *f = &aq->fish[i];
        const fish_t *leader;
        float         radius, offset;
        int           n;

        f->catching_up = 0;
        if (f->mode != FISH_SWIMMING || f->turn_timer > 0.0f)
            continue;
        leader = shoal_leader(aq, f, &n);
        if (n < 2 || leader == NULL || leader == f)
            continue;                                   /* yolg'iz baliq yoki yetakchining o'zi */
        radius = SHOAL_RADIUS + SHOAL_PER_FISH * n;
        if (radius > aq->width / 4.0f)
            radius = aq->width / 4.0f;
        offset = (f->x + fish_width(f) / 2.0f) - (leader->x + fish_width(leader) / 2.0f);
        /* Uzoqda va yetakchi tomonga suzmoqda — tezlashadi (yetib oladi) */
        f->catching_up = (fabsf(offset) > radius && offset * f->dir < 0.0f);
        if (offset * f->dir > radius)                   /* uzoqda va yana uzoqlashmoqda */
            fish_turn_around(f);
        else if (f->dir != leader->dir && fabsf(offset) < radius * 0.5f)
            fish_turn_around(f);                        /* yonida — yetakchi tomonga buriladi */
    }
}

/* Bir kadrlik animatsiya qadami (dt — o'tgan vaqt, s) */
void aquarium_update(aquarium_t *aq, float dt)
{
    swim_area_t area;

    aq->time += dt;
    update_water_state(aq, dt);
    steer_shoals(aq);
    aquarium_swim_area(aq, &area);
    for (int i = 0; i < aq->fish_count; i++)
        fish_update(&aq->fish[i], dt, &area);
    spawn_trails(aq, dt);
    spawn_fault_bubbles(aq, dt);
    update_bubbles(aq, dt);
    remove_gone_fish(aq);
}
