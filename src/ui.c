/*
 * ui.c — foydalanuvchi bilan muloqot: tugmalar, baliq tanlash, kill/stop/continue
 * va xavfsizlik qoidalari (PID 0/1, dasturning o'zi va otasiga signal rad etiladi).
 */
#include "ui.h"

#include <curses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "snapshot.h"

#define KILL_CHECK_DELAY 2.0   /* SIGTERM'dan keyin shuncha soniyada tirikligini tekshiramiz */

/* UI holatini boshlang'ich qiymatlarga keltiradi */
void ui_init(ui_t *ui)
{
    memset(ui, 0, sizeof(*ui));
    ui->view.speed_factor = 1.0f;
}

/* So'rov rejimiga o'tadi va pastdagi oynada matnni ko'rsatadi */
static void set_prompt(ui_t *ui, ui_mode_t mode, const char *text)
{
    ui->mode = mode;
    snprintf(ui->prompt, sizeof(ui->prompt), "%s", text);
    ui->view.prompt = ui->prompt;
}

/* So'rovni yopib, oddiy rejimga qaytadi */
static void clear_prompt(ui_t *ui)
{
    ui->mode = UI_NORMAL;
    ui->view.prompt = NULL;
}

/* ---------------------------- Tanlash ---------------------------- */

/* qsort uchun: baliqlarni chapdan o'ngga (x bo'yicha) tartiblash */
static int compare_fish_x(const void *a, const void *b)
{
    const fish_t *fa = *(const fish_t *const *)a;
    const fish_t *fb = *(const fish_t *const *)b;

    if (fa->x != fb->x)
        return (fa->x > fb->x) - (fa->x < fb->x);
    return (fa->info.pid > fb->info.pid) - (fa->info.pid < fb->info.pid);
}

/* Keyingi (step = +1) yoki oldingi (step = -1) baliqni tanlaydi, chapdan o'ngga tartibda */
static void select_step(aquarium_t *aq, int step)
{
    const fish_t **order = malloc(sizeof(*order) * (aq->fish_count ? aq->fish_count : 1));
    int n = 0, cur = -1;

    if (order == NULL)
        return;
    for (int i = 0; i < aq->fish_count; i++)
        if (fish_is_selectable(&aq->fish[i]))
            order[n++] = &aq->fish[i];
    if (n > 0) {
        qsort(order, n, sizeof(*order), compare_fish_x);
        for (int i = 0; i < n; i++)
            if (order[i]->info.pid == aq->selected_pid)
                cur = i;
        if (cur < 0)
            cur = step > 0 ? 0 : n - 1;           /* hech narsa tanlanmagan — birinchisi */
        else
            cur = (cur + step + n) % n;           /* oxiridan keyin boshiga qaytadi */
        aq->selected_pid = order[cur]->info.pid;
        sampler_request_now();                    /* tanlanganning oilasi darhol ko'rinsin */
    }
    free(order);
}

/* Sichqoncha bosilgan joydagi baliqni tanlaydi (bo'sh joy bosilsa — tanlov olinadi) */
static void handle_mouse(aquarium_t *aq)
{
    MEVENT ev;

    if (getmouse(&ev) != OK)
        return;
    if (ev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED)) {
        aq->selected_pid = render_fish_at(aq, ev.y, ev.x);
        sampler_request_now();                    /* tanlanganning oilasi darhol ko'rinsin */
    }
}

/* Tanlangan baliq (yo'q bo'lsa NULL) */
static fish_t *selected_fish(aquarium_t *aq)
{
    fish_t *f = aq->selected_pid ? aquarium_find_fish(aq, aq->selected_pid) : NULL;

    return (f != NULL && fish_is_selectable(f)) ? f : NULL;
}

/* ---------------------------- Signallar ---------------------------- */

/* Xavfsizlik qoidasi (TZ 5): PID 0 va 1, dasturning o'zi va uning otasi (terminal)
 * himoyalangan. Qaytaradi: rad etish sababi yoki NULL (ruxsat). */
static const char *protection_reason(const aquarium_t *aq, int pid)
{
    const proc_info_t *self = aquarium_find_proc(aq, proc_self_pid());

    if (pid == 0 || pid == 1)
        return "tizimning asosiy jarayoni";
    if (pid == proc_self_pid())
        return "bu akvariumning o'zi";
    if (self != NULL && pid == self->ppid)
        return "akvarium ishlayotgan terminal";
    return NULL;
}

/* Amal ruxsat etilganmi; rad etilsa jurnalga sababini yozadi */
static int action_allowed(aquarium_t *aq, const fish_t *f, const char *action)
{
    const char *why = protection_reason(aq, f->info.pid);

    if (why == NULL)
        return 1;
    eventlog_add(&aq->log, EV_ERROR, "Rad etildi: %s %s (PID %d) - %s",
                 f->info.name, action, f->info.pid, why);
    return 0;
}

/* Platforma amalining natijasini jurnalga yozadi; muvaffaqiyatli bo'lsa 1 qaytaradi */
static int log_result(aquarium_t *aq, int status, const fish_t *f, const char *done_text)
{
    if (status != 0) {
        eventlog_add(&aq->log, EV_ERROR, "%s", proc_last_error());   /* masalan "Ruxsat yo'q: ..." */
        return 0;
    }
    eventlog_add(&aq->log, EV_SIGNAL, "%s: %s (PID %d)", done_text, f->info.name, f->info.pid);
    sampler_request_now();                       /* natija tezroq ko'rinsin */
    return 1;
}

/* k: tasdiqlash so'rovini ochadi */
static void ask_kill(ui_t *ui, aquarium_t *aq)
{
    fish_t *f = selected_fish(aq);
    char    text[160];

    if (f == NULL || !action_allowed(aq, f, "tugatish"))
        return;
    ui->target_pid = f->info.pid;
    snprintf(ui->target_name, sizeof(ui->target_name), "%s", f->info.name);
    snprintf(text, sizeof(text), "%s (PID %d) tugatilsinmi? [y/n]", f->info.name, f->info.pid);
    set_prompt(ui, UI_CONFIRM_KILL, text);
}

/* s / c: muzlatish yoki davom ettirish (SIGSTOP/SIGCONT yoki Suspend/ResumeThread) */
static void suspend_or_resume(aquarium_t *aq, int suspend)
{
    fish_t *f = selected_fish(aq);

    if (f == NULL)
        return;
    if (suspend) {
        if (action_allowed(aq, f, "muzlatish") &&
            log_result(aq, proc_suspend(f->info.pid), f, "muzlatildi"))
            f->info.state = PS_STOPPED;          /* baliq darhol qotadi */
    } else if (log_result(aq, proc_resume(f->info.pid), f, "davom ettirildi")) {
        f->info.state = PS_SLEEPING;
    }
}

/* [ / ]: tanlangan jarayon prioritetini bir pog'ona pasaytiradi (step = -1) yoki
 * oshiradi (+1). Rejalashtiruvchi CPU'ni prioritet bo'yicha taqsimlaydi — CPU uchun
 * raqobat bo'lsa (tools/poyga), baliq tezligi darhol o'zgaradi. */
static void change_priority(aquarium_t *aq, int step)
{
    fish_t *f = selected_fish(aq);
    int     old_level, new_level;

    if (f == NULL || !action_allowed(aq, f, "prioritet"))
        return;
    old_level = f->info.priority;
    new_level = old_level + step;
    if (new_level < PRIO_MIN || new_level > PRIO_MAX) {
        eventlog_add(&aq->log, EV_ERROR, "Prioritet allaqachon %s: %s (PID %d)",
                     render_priority_name(old_level), f->info.name, f->info.pid);
        return;
    }
    if (proc_set_priority(f->info.pid, new_level) != 0) {
        eventlog_add(&aq->log, EV_ERROR, "%s", proc_last_error());
        return;
    }
    f->info.priority = new_level;                 /* belgi darhol yangilansin */
    eventlog_add(&aq->log, EV_PRIORITY, "prioritet: %s (PID %d) %s -> %s", f->info.name,
                 f->info.pid, render_priority_name(old_level), render_priority_name(new_level));
    sampler_request_now();
}

/* ------------------------- "Natija" oynasi ------------------------- */

/* Qo'lda yozilgan buyruq uchun "demo" yozuvi: vaqti noma'lum, umumiy izohlar */
static const proc_demo_t CUSTOM_DEMO = {
    "O'z buyrug'ingiz", NULL, 0,
    "Siz yozgan buyruq ishlayapti; akvarium uning tugashini kutyapti.",
    "Siz yozgan buyruq akvariumning bola jarayoni sifatida ishladi."
};

/* Bola k tugmasi bilan tugatilgan bo'lsa — demo izohi o'rniga */
#define NOTE_KILLED "Siz uni k tugmasi bilan tugatdingiz: jarayon o'z ishini oxirigacha qilmadi."

/* "Natija" oynasini to'ldiradi va RESULT_SHOW_SECONDS ga ko'rsatadi.
 * line3 — ixtiyoriy (NULL bo'lsa bo'sh qator). */
static void show_result(ui_t *ui, double now, const char *title,
                        const char *line1, const char *line2, const char *line3)
{
    const char *lines[RESULT_LINES] = { line1, line2, line3 };

    snprintf(ui->view.result_title, sizeof(ui->view.result_title), "%s", title);
    for (int i = 0; i < RESULT_LINES; i++)
        snprintf(ui->view.result_text[i], sizeof(ui->view.result_text[i]), "%s",
                 lines[i] != NULL ? lines[i] : "");
    ui->view.show_result = 1;
    ui->result_until = now + RESULT_SHOW_SECONDS;
}

/* Yangi ikra bolasini jadvalga yozadi (tugaganda nomi va izohi kerak bo'ladi).
 * Jadval to'lsa — bola baribir ishlaydi, faqat "Natija" oynasi chiqmaydi. */
static void remember_child(ui_t *ui, int pid, const char *label, const proc_demo_t *demo, double now)
{
    for (int i = 0; i < SPAWN_TRACK_MAX; i++) {
        spawn_record_t *r = &ui->children[i];

        if (r->pid == 0) {
            r->pid = pid;
            r->started = now;
            r->demo = demo;
            r->killed = 0;
            snprintf(r->label, sizeof(r->label), "%.60s", label);
            return;
        }
    }
}

/* Jadvaldan pid bo'yicha yozuvni topadi (yo'q bo'lsa NULL) */
static spawn_record_t *find_child(ui_t *ui, int pid)
{
    for (int i = 0; i < SPAWN_TRACK_MAX; i++)
        if (ui->children[i].pid == pid)
            return &ui->children[i];
    return NULL;
}

/* Qaytish kodini oddiy tilga o'giradi: 0 — muvaffaqiyat, 127 — exec xatosi, ... */
static void describe_exit(char *buf, size_t size, int code, int by_signal, double seconds)
{
    if (by_signal)
        snprintf(buf, size, "Ishladi %.1f s. Signal %d bilan o'ldirildi (15 = SIGTERM, 9 = SIGKILL).",
                 seconds, code);
    else if (code == 0)
        snprintf(buf, size, "Ishladi %.1f s. Qaytish kodi 0 - muvaffaqiyatli tugadi.", seconds);
    else if (code == SPAWN_EXEC_FAILED)
        snprintf(buf, size, "Ishladi %.1f s. Qaytish kodi 127 - exec bajarilmadi: dastur topilmadi.",
                 seconds);
    else
        snprintf(buf, size, "Ishladi %.1f s. Qaytish kodi %d - 0 emas: xato yoki majburan tugatilgan.",
                 seconds, code);
}

/* Tasdiqlash oynasidagi javob (y/n) */
static void handle_confirm_key(ui_t *ui, aquarium_t *aq, int ch, double now)
{
    fish_t          tmp;
    spawn_record_t *child = find_child(ui, ui->target_pid);   /* ikra bolasimi? */

    memset(&tmp, 0, sizeof(tmp));
    tmp.info.pid = ui->target_pid;
    snprintf(tmp.info.name, sizeof(tmp.info.name), "%s", ui->target_name);

    if (ch == 'y' || ch == 'Y') {
        if (ui->mode == UI_CONFIRM_KILL) {
            if (log_result(aq, proc_kill(ui->target_pid), &tmp, "tugatish signali yuborildi")) {
                ui->kill_pid = ui->target_pid;       /* 2 s dan keyin tirikligini tekshiramiz */
                ui->kill_sent_at = now;
                if (child != NULL)
                    child->killed = 1;
            }
        } else {
            if (log_result(aq, proc_force_kill(ui->target_pid), &tmp, "majburan tugatildi") && child != NULL)
                child->killed = 1;
        }
        clear_prompt(ui);
    } else if (ch == 'n' || ch == 'N' || ch == 27) {
        clear_prompt(ui);
    }
}

/* ---------------------- Matn kiritish: filtr va ikra ---------------------- */

/* So'rov oynasidagi matnni yangilaydi: "Sarlavha: matn_" */
static void update_edit_prompt(ui_t *ui)
{
    const char *title = (ui->mode == UI_FILTER) ? "Filtr (nom)" : "Ikra - buyruq (fork+exec)";

    snprintf(ui->prompt, sizeof(ui->prompt), "%s: %s_", title, ui->edit);
    ui->view.prompt = ui->prompt;
}

/* Matn kiritish rejimini boshlaydi ("/" — filtr, "n" — ikra) */
static void start_edit(ui_t *ui, ui_mode_t mode, const char *initial)
{
    snprintf(ui->edit, sizeof(ui->edit), "%s", initial);
    ui->mode = mode;
    update_edit_prompt(ui);
}

/* Ikra: buyruqni yangi bola jarayon sifatida ishga tushiradi. label — jurnaldagi nom
 * (menyudan bo'lsa demo nomi, qo'lda yozilgan bo'lsa buyruqning o'zi), demo — kutilgan
 * vaqti, "Ishlamoqda" va "Natija" oynalaridagi matnlar. Akvarium — ota, yangi baliq
 * uning yonida paydo bo'ladi va tanlanadi. */
static void spawn_command(ui_t *ui, aquarium_t *aq, const char *command, const char *label,
                          const proc_demo_t *demo, double now)
{
    int  pid;
    char title[RESULT_LEN];

    if (command[0] == '\0')
        return;                                   /* bo'sh — bekor qilindi */
    if (proc_spawn(command, &pid) != 0) {
        /* jarayon umuman yaratilmadi (Windows: CreateProcess xatosi) — natija darhol */
        eventlog_add(&aq->log, EV_ERROR, "%s", proc_last_error());
        snprintf(title, sizeof(title), "Natija: %.60s", label);
        show_result(ui, now, title, "Jarayon yaratilmadi.", proc_last_error(), demo->note);
        return;
    }
    eventlog_add(&aq->log, EV_SPAWN, "ikra: %.40s (PID %d, ota: akvarium %d)",
                 label, pid, proc_self_pid());
    remember_child(ui, pid, label, demo, now);
    aq->selected_pid = pid;                       /* yangi baliq darhol tanlanadi */
    sampler_request_now();
}

/* Matnni tahrirlash: harflar, Backspace, Enter (qo'llash), Esc (bekor qilish) */
static void handle_edit_key(ui_t *ui, aquarium_t *aq, config_t *cfg, int ch, double now)
{
    size_t len = strlen(ui->edit);
    size_t max = (ui->mode == UI_FILTER) ? sizeof(cfg->filter) : sizeof(ui->edit);

    if (ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
        if (ui->mode == UI_FILTER) {
            /* bo'sh — filtr yo'q; uzunlik kiritishda FILTER_LEN - 1 bilan cheklangan */
            snprintf(cfg->filter, sizeof(cfg->filter), "%.*s", FILTER_LEN - 1, ui->edit);
            sampler_request_now();
        } else {
            spawn_command(ui, aq, ui->edit, ui->edit, &CUSTOM_DEMO, now);
        }
        clear_prompt(ui);
        return;
    }
    if (ch == 27) {
        clear_prompt(ui);
        return;
    }
    if ((ch == KEY_BACKSPACE || ch == 8 || ch == 127) && len > 0) {
        ui->edit[len - 1] = '\0';
    } else if (ch >= 32 && ch < 127 && len + 1 < max) {
        ui->edit[len] = (char)ch;
        ui->edit[len + 1] = '\0';
    }
    update_edit_prompt(ui);
}

/* ---------------------------- Ikra menyusi ---------------------------- */

#define MENU_CUSTOM_TITLE "O'z buyrug'ingizni yozish..."

/* "n": menyuni ochadi — platformaga mos tayyor demolar + oxirida qo'lda yozish */
static void open_spawn_menu(ui_t *ui)
{
    const proc_demo_t *demos;
    int                n = proc_demo_list(&demos);

    if (n > MENU_MAX - 1)
        n = MENU_MAX - 1;                         /* oxirgi joy — "o'z buyrug'ingiz" */
    for (int i = 0; i < n; i++)
        ui->view.menu_items[i] = demos[i].title;
    ui->view.menu_items[n] = MENU_CUSTOM_TITLE;
    ui->view.menu_count = n + 1;
    ui->view.menu_sel = 0;
    ui->mode = UI_SPAWN_MENU;
}

/* Menyuni yopadi */
static void close_spawn_menu(ui_t *ui)
{
    ui->view.menu_count = 0;
    ui->mode = UI_NORMAL;
}

/* Menyudagi tanlangan bandni bajaradi: demo — darhol ishga tushadi,
 * oxirgi band — buyruqni qo'lda yozish oynasi ochiladi */
static void run_menu_item(ui_t *ui, aquarium_t *aq, int index, double now)
{
    const proc_demo_t *demos;
    int                n = proc_demo_list(&demos);
    int                custom = (index == ui->view.menu_count - 1);
    char               name[64];

    close_spawn_menu(ui);
    if (custom)
        start_edit(ui, UI_SPAWN, "");
    else if (index >= 0 && index < n) {
        /* qisqa nom — sarlavhaning ":" gacha qismi ("Ping: 5 soniya ..." -> "Ping") */
        snprintf(name, sizeof(name), "%.*s", (int)strcspn(demos[index].title, ":"), demos[index].title);
        spawn_command(ui, aq, demos[index].command, name, &demos[index], now);
    }
}

/* Menyu tugmalari: strelkalar / Tab — yurish, 1..9 — to'g'ridan-to'g'ri tanlash,
 * Enter — bajarish, Esc yoki n — yopish */
static void handle_menu_key(ui_t *ui, aquarium_t *aq, int ch, double now)
{
    int count = ui->view.menu_count;

    if (ch == KEY_UP || ch == KEY_BTAB)
        ui->view.menu_sel = (ui->view.menu_sel + count - 1) % count;
    else if (ch == KEY_DOWN || ch == '\t')
        ui->view.menu_sel = (ui->view.menu_sel + 1) % count;
    else if (ch >= '1' && ch < '1' + count)
        run_menu_item(ui, aq, ch - '1', now);
    else if (ch == '\n' || ch == '\r' || ch == KEY_ENTER)
        run_menu_item(ui, aq, ui->view.menu_sel, now);
    else if (ch == 27 || ch == 'n' || ch == 'q')
        close_spawn_menu(ui);
}

/* ---------------------------- Tugmalar ---------------------------- */

/* Animatsiya tezligini o'zgartiradi (+/-), chegaralar ichida */
static void change_speed(ui_t *ui, float factor)
{
    float s = ui->view.speed_factor * factor;

    if (s < SPEED_FACTOR_MIN) s = SPEED_FACTOR_MIN;
    if (s > SPEED_FACTOR_MAX) s = SPEED_FACTOR_MAX;
    ui->view.speed_factor = s;
}

/* Ko'rinishga ta'sir qiluvchi sozlamalar: u, K, o (yangi snapshot so'raladi) */
static int handle_view_toggle(config_t *cfg, int ch)
{
    if (ch == 'u')
        cfg->only_mine = !cfg->only_mine;
    else if (ch == 'K')
        cfg->show_kernel = !cfg->show_kernel;
    else if (ch == 'o')
        cfg->sort_mode = (cfg->sort_mode == SORT_BY_RSS) ? SORT_BY_CPU : SORT_BY_RSS;
    else
        return 0;
    sampler_request_now();
    return 1;
}

/* Oddiy rejimdagi tugmalar */
static void handle_normal_key(ui_t *ui, aquarium_t *aq, config_t *cfg, int ch)
{
    if (handle_view_toggle(cfg, ch))
        return;
    switch (ch) {
    case 'q': case 'Q':           ui->quit = 1; break;
    case KEY_RIGHT: case '\t':    select_step(aq, +1); break;
    case KEY_LEFT: case KEY_BTAB: select_step(aq, -1); break;
    case KEY_MOUSE:               handle_mouse(aq); break;
    case '\n': case '\r': case KEY_ENTER:
        if (aq->selected_pid == 0)
            select_step(aq, +1);
        ui->view.show_info = !ui->view.show_info;
        break;
    case 'k':                     ask_kill(ui, aq); break;
    case 's':                     suspend_or_resume(aq, 1); break;
    case 'c':                     suspend_or_resume(aq, 0); break;
    case '/':                     start_edit(ui, UI_FILTER, cfg->filter); break;
    case 'n':                     open_spawn_menu(ui); break;
    case '[':                     change_priority(aq, -1); break;
    case ']':                     change_priority(aq, +1); break;
    case '+': case '=':           change_speed(ui, 1.25f); break;
    case '-': case '_':           change_speed(ui, 0.8f); break;
    case 'p':
        ui->view.paused = !ui->view.paused;
        sampler_set_paused(ui->view.paused);    /* pauzada snapshot ham olinmaydi */
        break;
    case 'h': case 'H': case '?': ui->view.show_help = !ui->view.show_help; break;
    case 27:                      ui->view.show_help = 0; ui->view.show_info = 0;
                                  ui->view.show_result = 0; break;
    default:                      break;
    }
}

/* Bitta tugmani joriy rejimga qarab qayta ishlaydi */
void ui_handle_key(ui_t *ui, aquarium_t *aq, config_t *cfg, int ch, double now)
{
    if (ch == 3) {                               /* Ctrl+C (raw rejimda tugma sifatida keladi) */
        ui->quit = 1;
        return;
    }
    switch (ui->mode) {
    case UI_CONFIRM_KILL:
    case UI_CONFIRM_FORCE: handle_confirm_key(ui, aq, ch, now); break;
    case UI_SPAWN_MENU:    handle_menu_key(ui, aq, ch, now); break;
    case UI_FILTER:
    case UI_SPAWN:         handle_edit_key(ui, aq, cfg, ch, now); break;
    default:               handle_normal_key(ui, aq, cfg, ch); break;
    }
}

/* Tugagan ikra bolasi uchun "Natija" oynasini chiqaradi: qancha ishladi, qaytish kodi
 * nimani bildiradi va demo nimani ko'rsatdi. Jadvalda bo'lmasa (to'lib qolgan) — jim. */
static void show_child_result(ui_t *ui, int pid, int code, int by_signal, double now)
{
    spawn_record_t *r = find_child(ui, pid);
    char            title[RESULT_LEN], how[RESULT_LEN];

    if (r == NULL)
        return;
    snprintf(title, sizeof(title), "Natija: %.60s (PID %d)", r->label, pid);
    describe_exit(how, sizeof(how), code, by_signal, now - r->started);
    show_result(ui, now, title, how, r->killed ? NOTE_KILLED : r->demo->note,
                "Ota (akvarium) wait orqali kodni oldi - bola jarayonlar jadvalidan o'chdi.");
    r->pid = 0;                                   /* jadvaldagi joy bo'shadi */
}

/* Ikra bolalaridan tugaganlarini "yig'ib oladi" (wait) va qaytish kodini jurnalga yozadi.
 * Ota wait qilmaguncha tugagan bola Linux'da zombi bo'lib turadi — shuning uchun har kadrda. */
static void reap_children(ui_t *ui, aquarium_t *aq, double now)
{
    int pid, code, by_signal;

    while (proc_reap(&pid, &code, &by_signal)) {
        const proc_info_t *p = aquarium_find_proc(aq, pid);
        const char        *name = p != NULL ? p->name : "bola";

        if (by_signal)
            eventlog_add(&aq->log, EV_EXIT, "wait: %s (PID %d) signal %d bilan o'ldirilgan",
                         name, pid, code);
        else if (code == SPAWN_EXEC_FAILED)
            eventlog_add(&aq->log, EV_ERROR, "wait: PID %d - exec bajarilmadi (buyruq topilmadi?)", pid);
        else
            eventlog_add(&aq->log, EV_EXIT, "wait: %s (PID %d) tugadi, qaytish kodi %d",
                         name, pid, code);
        show_child_result(ui, pid, code, by_signal, now);
    }
}

/* "Ishlamoqda" oynasi uchun ma'lumot: hali tugamagan ikra bolalari, har biri uchun
 * nomi, taymer ("qoldi 12 s") va progress. Vaqti noma'lum bo'lsa (bloknot) —
 * qancha vaqtdan beri ishlayotgani. Har kadrda chaqiriladi. */
static void update_running(ui_t *ui, double now)
{
    view_t *v = &ui->view;

    v->run_count = 0;
    for (int i = 0; i < SPAWN_TRACK_MAX && v->run_count < RUN_SHOW_MAX; i++) {
        const spawn_record_t *r = &ui->children[i];
        int                   k = v->run_count;
        double                elapsed = now - r->started;

        if (r->pid == 0)
            continue;
        snprintf(v->run_title[k], sizeof(v->run_title[k]), "%.50s (PID %d)", r->label, r->pid);
        v->run_doing[k] = r->demo->doing;
        if (r->demo->seconds <= 0) {
            snprintf(v->run_timer[k], sizeof(v->run_timer[k]), "%d s ishlayapti", (int)elapsed);
            v->run_progress[k] = -1.0f;
        } else if (elapsed < r->demo->seconds) {
            snprintf(v->run_timer[k], sizeof(v->run_timer[k]), "qoldi %d s",
                     (int)(r->demo->seconds - elapsed) + 1);
            v->run_progress[k] = (float)(elapsed / r->demo->seconds);
        } else {
            snprintf(v->run_timer[k], sizeof(v->run_timer[k]), "tugamoqda...");
            v->run_progress[k] = 1.0f;
        }
        v->run_count++;
    }
}

/* Har kadrda chaqiriladi: ikra bolalarini yig'ib oladi; SIGTERM'dan 2 s keyin jarayon
 * hali tirik bo'lsa — SIGKILL taklif qilinadi (TZ 3.1). SIGTERM'ni jarayon ushlab,
 * e'tiborsiz qoldirishi mumkin. */
void ui_tick(ui_t *ui, aquarium_t *aq, double now)
{
    const proc_info_t *p;
    char               text[160];

    reap_children(ui, aq, now);
    update_running(ui, now);
    if (ui->view.show_result && now > ui->result_until)
        ui->view.show_result = 0;                 /* "Natija" oynasi o'zi yopiladi */
    if (ui->kill_pid == 0 || now - ui->kill_sent_at < KILL_CHECK_DELAY || ui->mode != UI_NORMAL)
        return;
    p = aquarium_find_proc(aq, ui->kill_pid);
    if (p != NULL && strcmp(p->name, ui->target_name) == 0 && p->state != PS_ZOMBIE) {
        ui->target_pid = ui->kill_pid;
        snprintf(text, sizeof(text), "%s (PID %d) hali tirik. Majburan tugatilsinmi (SIGKILL)? [y/n]",
                 p->name, p->pid);
        set_prompt(ui, UI_CONFIRM_FORCE, text);
    }
    ui->kill_pid = 0;
}
