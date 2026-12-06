/*
 * fish.c — bitta baliqning mantiqi: o'lcham darajasi, sprite tanlash va harakat.
 * Koordinatalar float, harakat silliq: tezlik lerp bilan o'zgaradi, burilishda
 * baliq sekinlashib, "yuzini" ko'rsatib, qayta tezlanadi.
 */
#include "fish.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

#define PI_F 3.14159265f

/* ---------------------------- Sprite'lar ----------------------------
 * Hammasi O'NGGA qaragan holda yozilgan; chapga qaragani mirror_char() bilan
 * olinadi. Bo'sh joy (' ') — shaffof: u yerda suv ko'rinib turadi.
 * [o'lcham][kadr][qator]; kadr 0/1 — dum qimirlashi. */
static const wchar_t *SPRITES_UNICODE[4][2][SPRITE_MAX_H] = {
    { { L"»°▶" },        { L"›°▶" } },
    { { L"><(((°▶" },    { L"=<(((°▶" } },
    { { L"><((((((°▶" }, { L"=<((((((°▶" } },
    { { L"      ▄▄▄▄▄▄   ",
        L"▀▄▄▄████████°█▄",
        L"▄▀  ▀▀██████▀▀ " },
      { L"      ▄▄▄▄▄▄   ",
        L"▄▄▄▄████████°█▄",
        L"▀▀  ▀▀██████▀▀ " } },
};

static const wchar_t *SPRITES_ASCII[4][2][SPRITE_MAX_H] = {
    { { L"><>" },        { L"=<>" } },
    { { L"><(((o>" },    { L"=<(((o>" } },
    { { L"><((((((o>" }, { L"=<((((((o>" } },
    { { L"     ________  ",
        L"\\__/       o  >",
        L"/  \\________/  " },
      { L"     ________  ",
        L"___/       o  >",
        L"   \\________/  " } },
};

/* Burilish kadri: baliq bizga "yuzi" bilan qaragan payt */
static const wchar_t *TURN_UNICODE[4][SPRITE_MAX_H] = {
    { L"(°)" }, { L"((°°))" }, { L"(((°°)))" },
    { L" ▄▄▄ ", L"█°█°█", L" ▀▀▀ " },
};
static const wchar_t *TURN_ASCII[4][SPRITE_MAX_H] = {
    { L"(o)" }, { L"((oo))" }, { L"(((oo)))" },
    { L" ___ ", L"(o o)", L" --- " },
};

/* Zombi — skelet-baliq (TZ 4.2) */
static const wchar_t *ZOMBIE_UNICODE = L"»┼┼┼°▶";
static const wchar_t *ZOMBIE_ASCII   = L">+++o>";

static const int SPRITE_HEIGHT[4] = { 1, 1, 1, 3 };

/* ---------------------------- Yordamchilar ---------------------------- */

/* [min, max] oralig'idagi tasodifiy float */
static float rand_range(float min, float max)
{
    return min + (max - min) * ((float)rand() / (float)RAND_MAX);
}

/* Belgining ko'zgudagi aksi (baliq chapga qaraganda) */
static wchar_t mirror_char(wchar_t c)
{
    switch (c) {
    case L'<': return L'>';   case L'>': return L'<';
    case L'(': return L')';   case L')': return L'(';
    case L'/': return L'\\';  case L'\\': return L'/';
    case L'▶': return L'◀';   case L'◀': return L'▶';
    case L'»': return L'«';   case L'«': return L'»';
    case L'›': return L'‹';   case L'‹': return L'›';
    default:   return c;
    }
}

/* Belgining vertikal aksi (o'lgan baliq ag'dariladi) */
static wchar_t flip_char(wchar_t c)
{
    switch (c) {
    case L'▄': return L'▀';
    case L'▀': return L'▄';
    case L'°': case L'o': return L'x';   /* "o'lik" ko'z */
    default:   return c;
    }
}

/* RSS (KB) bo'yicha baliq o'lchami darajasini qaytaradi */
fish_size_t fish_size_from_rss(unsigned long rss_kb)
{
    if (rss_kb < RSS_SMALL_KB)
        return FISH_TINY;
    if (rss_kb < RSS_MEDIUM_KB)
        return FISH_SMALL;
    if (rss_kb < RSS_WHALE_KB)
        return FISH_MEDIUM;
    return FISH_WHALE;
}

/* Hozir ekranda ko'rsatiladigan o'lcham (o'sish effekti paytida eski/yangi almashinadi) */
static fish_size_t shown_size(const fish_t *f)
{
    if (f->grow_timer > 0.0f && ((int)(f->grow_timer * 8.0f) % 2) == 1)
        return f->prev_size;
    return f->size;
}

/* Zombi sprite'i ishlatiladimi */
static int shows_zombie(const fish_t *f)
{
    return f->info.state == PS_ZOMBIE && f->mode != FISH_DYING;
}

/* Baliq kengligi (katak) */
int fish_width(const fish_t *f)
{
    if (shows_zombie(f))
        return (int)wcslen(ZOMBIE_ASCII);
    return (int)wcslen(SPRITES_ASCII[shown_size(f)][0][SPRITE_HEIGHT[shown_size(f)] / 2]);
}

/* Baliq balandligi (qator) */
int fish_height(const fish_t *f)
{
    return shows_zombie(f) ? 1 : SPRITE_HEIGHT[shown_size(f)];
}

/* ---------------------------- Holat ---------------------------- */

/* Baliq hozir qanday tezlikka intilishi kerak (katak/s) */
static float target_speed(const fish_t *f)
{
    float v;

    if (f->info.state == PS_STOPPED || f->info.state == PS_ZOMBIE)
        return 0.0f;   /* muzlagan va zombi baliq suzmaydi */
    /* TZ 4.2: v = v_min + (cpu / 100) × (v_max − v_min) */
    v = FISH_SPEED_MIN + (float)(f->info.cpu_percent / 100.0) * (FISH_SPEED_MAX - FISH_SPEED_MIN);
    if (f->layer == 0)
        v *= BACK_LAYER_SPEED;
    if (f->mode == FISH_ENTERING && v < ENTER_SPEED)
        v = ENTER_SPEED;
    return v;
}

/* Tarixga yangi o'lchovni qo'shadi; to'lsa eng eskisi chiqarib yuboriladi */
static void push_history(fish_t *f, const proc_info_t *p)
{
    if (f->hist_len == HIST_LEN) {
        memmove(f->cpu_hist, f->cpu_hist + 1, sizeof(f->cpu_hist[0]) * (HIST_LEN - 1));
        memmove(f->rss_hist, f->rss_hist + 1, sizeof(f->rss_hist[0]) * (HIST_LEN - 1));
        f->hist_len--;
    }
    f->cpu_hist[f->hist_len] = (float)p->cpu_percent;
    f->rss_hist[f->hist_len] = p->rss_kb;
    f->hist_len++;
}

/* RAM'ga qarab nisbiy chuqurlik: 0 — eng tepa (lo_kb), 1 — eng tub (hi_kb).
 * Shkala logarifmik: 10 MB -> 100 MB va 100 MB -> 1 GB bir xil masofada —
 * aks holda bitta 2 GB'lik jarayon hamma boshqalarni tepaga siqib qo'yardi.
 * render.c chap chetdagi o'lchov chizig'ini ham shu funksiya bilan chizadi. */
float fish_depth_fraction(unsigned long rss_kb, unsigned long lo_kb, unsigned long hi_kb)
{
    float lo = log10f((float)lo_kb), hi = log10f((float)hi_kb);
    float k  = (log10f((float)(rss_kb > 1 ? rss_kb : 1)) - lo) / (hi - lo);

    return k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k);
}

/* Baliq qaysi qatorda suzishi kerak: RAM chuqurligi + biroz tasodifiy siljish
 * (hammasi bitta chiziqda tizilib qolmasin). Baliqning o'rtasi shkalaga to'g'ri keladi. */
float fish_depth_y(const fish_t *f, const swim_area_t *area)
{
    float k = fish_depth_fraction(f->info.rss_kb, area->depth_lo_kb, area->depth_hi_kb);
    float center = area->top + k * (area->bottom - area->top);
    float y      = center - (fish_height(f) - 1) / 2.0f + rand_range(-DEPTH_JITTER, DEPTH_JITTER);
    float max_y  = area->bottom - fish_height(f) + 1;

    if (y > max_y) y = max_y;
    if (y < area->top) y = area->top;
    return y;
}

/* Yangi baliqni jarayon ma'lumotidan yaratadi.
 * entering = 1 — chetdan suzib kiradi, 0 — tasodifiy joyda paydo bo'ladi. */
void fish_init(fish_t *f, const proc_info_t *p, int family, int family_pid,
               const swim_area_t *area, int entering)
{
    memset(f, 0, sizeof(*f));
    f->info       = *p;
    push_history(f, p);
    f->family     = family;
    f->family_pid = family_pid;
    /* Qatlam PID'dan deterministik: har safar bir xil jarayon bir xil qatlamda */
    f->layer      = (p->pid % BACK_LAYER_EVERY == 0) ? 0 : 1;
    f->size       = fish_size_from_rss(p->rss_kb);
    f->prev_size  = f->size;
    f->mode       = entering ? FISH_ENTERING : FISH_SWIMMING;
    f->dir        = (rand() % 2) ? 1 : -1;

    /* Har baliqning o'z to'lqini — hammasi bir xil tebranmasin */
    f->wave_phase = rand_range(0.0f, 2.0f * PI_F);
    f->wave_amp   = (f->size == FISH_WHALE) ? rand_range(0.2f, 0.4f) : rand_range(0.2f, 0.7f);  /* kichik — chuqurlik o'qilsin */
    f->wave_freq  = rand_range(0.5f, 1.4f);
    f->tail_phase = rand_range(0.0f, 2.0f);
    f->wander_timer = rand_range(WANDER_MIN_TIME, WANDER_MAX_TIME);

    f->base_y = f->target_y = fish_depth_y(f, area);     /* katta RAM — chuqurroqda */
    f->y = f->base_y;
    if (entering) {
        /* Chetdan har xil masofadan kirib, akvarium ichidagi tasodifiy joygacha suzadi —
         * bir vaqtda kirgan baliqlar ustun bo'lib qolmasin */
        float extra = rand_range(0.0f, ENTER_SPREAD);

        f->x = (f->dir > 0) ? -fish_width(f) - extra : area->width + extra;
        f->enter_target_x = rand_range(area->width * 0.1f, area->width * 0.9f - fish_width(f));
    } else
        f->x = rand_range(0.0f, (float)(area->width - fish_width(f)));
    f->speed = target_speed(f);
}

/* Yangi snapshot ma'lumotini qabul qiladi; o'lcham o'zgarsa o'sish effekti boshlanadi */
void fish_set_info(fish_t *f, const proc_info_t *p)
{
    fish_size_t new_size = fish_size_from_rss(p->rss_kb);

    f->info = *p;
    push_history(f, p);
    if (new_size != f->size) {
        f->prev_size  = f->size;
        f->size       = new_size;
        f->grow_timer = GROW_TIME;
    }
}

/* Haqiqatan yangi jarayon (fork/exec): NEW_MARK_TIME davomida belgi bilan ko'rsatiladi.
 * Baliq chetdan uzoqda emas, darhol ekran chetidan kiradi — paydo bo'lgan joyi ko'rinsin. */
void fish_mark_new(fish_t *f, const swim_area_t *area)
{
    f->new_timer = NEW_MARK_TIME;
    f->was_new = 1;
    if (f->mode == FISH_ENTERING)
        f->x = (f->dir > 0) ? (float)-fish_width(f) : (float)area->width;
}

/* Orqaga burilish (masalan, oila to'dasidan uzoqlashganda). Allaqachon burilayotgan,
 * qotgan yoki kirib kelayotgan baliq burilmaydi. */
void fish_turn_around(fish_t *f)
{
    if (f->mode == FISH_SWIMMING && f->turn_timer <= 0.0f && f->speed > 0.05f)
        f->turn_timer = TURN_TIME;
}

/* Jarayon tugadi: baliq o'lim animatsiyasini boshlaydi */
void fish_start_dying(fish_t *f)
{
    f->new_timer  = 0.0f;
    f->mode       = FISH_DYING;
    f->mode_timer = 0.0f;
    f->turn_timer = 0.0f;   /* DYING'da bu maydon yuzadagi vaqtni sanaydi */
    f->grow_timer = 0.0f;
}

/* Jarayon tirik, lekin ekrandan chiqariladi (filtr yoki saralash) — jim xiralashadi */
void fish_start_leaving(fish_t *f)
{
    f->mode       = FISH_LEAVING;
    f->mode_timer = 0.0f;
}

/* Gorizontal harakat: tezlikni silliq o'zgartirish, devorda burilish */
static void update_horizontal(fish_t *f, float dt, const swim_area_t *area)
{
    float lerp = dt / SPEED_LERP_TIME;
    float factor = 1.0f;
    float half = TURN_TIME / 2.0f;
    int   w = fish_width(f);

    /* Tezlanish/sekinlanish: yangi tezlikka keskin emas, ~1 s da yetib boriladi */
    f->speed += (target_speed(f) - f->speed) * (lerp > 1.0f ? 1.0f : lerp);

    if (f->turn_timer > 0.0f) {
        float before = f->turn_timer;

        f->turn_timer -= dt;
        if (before > half && f->turn_timer <= half)
            f->dir = -f->dir;                       /* burilish o'rtasida yo'nalish almashadi */
        factor = fabsf(f->turn_timer - half) / half; /* 1 -> 0 -> 1: sekinlash va tezlanish */
    }
    if (f->catching_up)
        factor *= SHOAL_CATCHUP;                    /* to'daga yetib olish */
    f->x += (float)f->dir * f->speed * factor * dt;

    if (f->mode == FISH_ENTERING) {
        /* Manzilga yetdi — oddiy suzishga o'tadi, tezlik lerp bilan silliq kamayadi */
        if ((f->dir > 0 && f->x >= f->enter_target_x) || (f->dir < 0 && f->x <= f->enter_target_x))
            f->mode = FISH_SWIMMING;
        return;
    }
    /* Devorga yetsa burilish boshlanadi (oldindan, sekinlashga joy qoldirib) */
    if (f->turn_timer <= 0.0f && f->speed > 0.05f &&
        ((f->dir > 0 && f->x + w >= area->width - 1.0f) || (f->dir < 0 && f->x <= 1.0f)))
        f->turn_timer = TURN_TIME;
    if (f->mode != FISH_LEAVING) {
        if (f->x < 0.0f) f->x = 0.0f;
        if (f->x > area->width - w) f->x = (float)(area->width - w);
    }
}

/* Vertikal harakat: chuqurlik sekin o'zgaradi + sinusoidal tebranish */
static void update_vertical(fish_t *f, float dt, const swim_area_t *area)
{
    float max_y = area->bottom - fish_height(f) + 1;

    if (f->info.state == PS_ZOMBIE) {
        /* Skelet sekin cho'kib, qum ustida yotadi */
        f->base_y += ZOMBIE_SINK_SPEED * dt;
        if (f->base_y > max_y)
            f->base_y = max_y;
        f->y = f->base_y;
        return;
    }
    if (f->info.state != PS_STOPPED) {
        f->wander_timer -= dt;
        if (f->wander_timer <= 0.0f) {
            f->target_y = fish_depth_y(f, area);          /* RAM o'zgargan bo'lsa — yangi chuqurlik */
            f->wander_timer = rand_range(WANDER_MIN_TIME, WANDER_MAX_TIME);
        }
        f->base_y += (f->target_y - f->base_y) * (dt * 0.3f);
        f->wave_phase += f->wave_freq * dt;     /* muzlagan baliqning to'lqini ham to'xtaydi */
    }
    f->y = f->base_y + sinf(f->wave_phase) * f->wave_amp;
    if (f->y < area->top) f->y = area->top;
    if (f->y > max_y) f->y = max_y;
}

/* O'layotgan baliq: to'xtaydi, ag'dariladi, yuzaga ko'tariladi, xiralashadi */
static void update_dying(fish_t *f, float dt, const swim_area_t *area)
{
    float surface = area->top - 1.0f;

    if (f->mode_timer < DYING_FLIP_TIME) {
        f->speed *= 0.9f;                       /* to'xtash */
        f->x += (float)f->dir * f->speed * dt;
        return;
    }
    if (f->y > surface) {
        f->y -= DYING_RISE_SPEED * dt;          /* yuzaga qalqib chiqish */
        if (f->y < surface)
            f->y = surface;
    } else {
        f->grow_timer = 0.0f;
        f->turn_timer += dt;                    /* yuzada: xiralashish vaqti */
    }
}

/* Baliqning bir kadrlik holatini yangilaydi (dt — o'tgan vaqt, s) */
void fish_update(fish_t *f, float dt, const swim_area_t *area)
{
    f->mode_timer += dt;
    if (f->grow_timer > 0.0f)
        f->grow_timer -= dt;
    /* Yangi belgi vaqti baliq ekranga kirgandan keyin sanaladi — chetdan tashqarida kamaymaydi */
    if (f->new_timer > 0.0f && f->x + fish_width(f) > 0.0f && f->x < (float)area->width)
        f->new_timer -= dt;

    if (f->mode == FISH_DYING) {
        update_dying(f, dt, area);
        return;
    }
    update_horizontal(f, dt, area);
    update_vertical(f, dt, area);
    if (f->info.state != PS_STOPPED && f->info.state != PS_ZOMBIE)
        f->tail_phase += dt * (2.0f + f->speed * 0.5f);   /* tezroq suzsa dum tezroq qimirlaydi */
}

/* Xiralashish darajasi: 0 — to'liq ko'rinadi, 1 — butunlay yo'qoldi */
float fish_fade(const fish_t *f)
{
    float t;

    if (f->mode == FISH_DYING)
        t = f->turn_timer;          /* DYING'da turn_timer yuzadagi vaqtni sanaydi */
    else if (f->mode == FISH_LEAVING)
        t = f->mode_timer;
    else
        return 0.0f;
    return t >= FADE_TIME ? 1.0f : t / FADE_TIME;
}

/* Baliq butunlay yo'qoldimi (ro'yxatdan o'chirish mumkin) */
int fish_is_gone(const fish_t *f)
{
    return fish_fade(f) >= 1.0f;
}

/* Baliqni tanlash mumkinmi (o'layotgan yoki chiqib ketayotganini emas) */
int fish_is_selectable(const fish_t *f)
{
    return f->mode == FISH_SWIMMING || f->mode == FISH_ENTERING;
}

/* Ko'rsatiladigan manba sprite qatorini tanlaydi (aks ettirishdan oldin) */
static const wchar_t *source_row(const fish_t *f, int row, int unicode, int *pad)
{
    fish_size_t size = shown_size(f);
    float       half = TURN_TIME / 2.0f;
    int         frame;

    *pad = 0;
    if (shows_zombie(f))
        return unicode ? ZOMBIE_UNICODE : ZOMBIE_ASCII;

    /* Burilishning o'rta qismida "yuz" kadri, chetlari bo'ylab markazlanadi */
    if (f->turn_timer > 0.0f && f->mode != FISH_DYING &&
        fabsf(f->turn_timer - half) < TURN_TIME * 0.2f) {
        const wchar_t *turn = unicode ? TURN_UNICODE[size][row] : TURN_ASCII[size][row];

        *pad = (fish_width(f) - (int)wcslen(turn)) / 2;
        return turn;
    }
    frame = (f->mode == FISH_DYING || f->info.state == PS_STOPPED) ? 0 : ((int)f->tail_phase % 2);
    return unicode ? SPRITES_UNICODE[size][frame][row] : SPRITES_ASCII[size][frame][row];
}

/* Sprite'ning row-qatorini out ga yozadi (yo'nalish va ag'darilish hisobga olingan).
 * Qaytaradi: yozilgan belgilar soni (0 — bunday qator yo'q). */
int fish_sprite_row(const fish_t *f, int row, int unicode, wchar_t *out)
{
    int            h = fish_height(f);
    int            upside_down = (f->mode == FISH_DYING && f->mode_timer >= DYING_FLIP_TIME);
    const wchar_t *src;
    int            pad, len, w = fish_width(f);

    if (row < 0 || row >= h)
        return 0;
    src = source_row(f, upside_down ? h - 1 - row : row, unicode, &pad);
    len = (int)wcslen(src);

    for (int i = 0; i < w; i++)
        out[i] = L' ';
    for (int i = 0; i < len && pad + i < w; i++) {
        wchar_t c = src[i];

        if (upside_down)
            c = flip_char(c);
        if (f->dir < 0)
            out[w - 1 - (pad + i)] = mirror_char(c);   /* chapga: teskari tartib + aks */
        else
            out[pad + i] = c;
    }
    out[w] = L'\0';
    return w;
}
