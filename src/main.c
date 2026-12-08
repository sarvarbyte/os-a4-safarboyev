/*
 * main.c — dasturga kirish nuqtasi: buyruq qatori argumentlarini o'qiydi,
 * platforma qatlamini ishga tushiradi va kerakli rejimni (--list yoki akvarium)
 * boshlaydi.
 */
#include <curses.h>
#include <locale.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "aquarium.h"
#include "config.h"
#include "eventlog.h"
#include "proc.h"
#include "render.h"
#include "snapshot.h"
#include "ui.h"

/* Qisqa yordam matnini chiqaradi */
static void print_usage(const char *prog)
{
    printf("Foydalanish: %s [-i SONIYA] [-n MAX_BALIQ] [-u] [--fps N] [--list] [--no-intro] [--ascii] [--help]\n", prog);
    printf("  -i %.1f      yangilanish oralig'i (%.1f..%.1f)\n",
           DEFAULT_INTERVAL, INTERVAL_MIN, INTERVAL_MAX);
    printf("  -n %d       ekrandagi baliqlar chegarasi (1..%d)\n",
           DEFAULT_MAX_FISH, MAX_FISH_LIMIT);
    printf("  -u          faqat o'z jarayonlarim\n");
    printf("  --fps %-5d kadrlar soni / soniya (%d..%d)\n", TARGET_FPS, FPS_MIN, FPS_MAX);
    printf("  --list      akvariumsiz: jarayonlarni jadval qilib chiqaradi (ps ga o'xshash)\n");
    printf("  --no-intro  boshlang'ich introni o'tkazib yuborish\n");
    printf("  --ascii     Unicode o'rniga oddiy ASCII belgilar\n");
    printf("  --help      shu yordam\n");
}

/* Sozlamalarni standart qiymatlar bilan to'ldiradi */
static void config_set_defaults(config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->interval  = DEFAULT_INTERVAL;
    cfg->max_fish  = DEFAULT_MAX_FISH;
    cfg->fps       = TARGET_FPS;
    cfg->sort_mode = SORT_BY_RSS;
}

/* Matnni [min, max] oralig'idagi haqiqiy songa aylantiradi; 0 = OK */
static int parse_double(const char *text, double min, double max, double *out)
{
    char  *end;
    double value = strtod(text, &end);

    if (end == text || *end != '\0' || value < min || value > max)
        return -1;
    *out = value;
    return 0;
}

/* Matnni [min, max] oralig'idagi butun songa aylantiradi; 0 = OK */
static int parse_int(const char *text, int min, int max, int *out)
{
    char *end;
    long  value = strtol(text, &end, 10);

    if (end == text || *end != '\0' || value < min || value > max)
        return -1;
    *out = (int)value;
    return 0;
}

/* Argumentlarni o'qib cfg ga yozadi.
 * Qaytaradi: 0 = davom etish, 1 = --help (chiqish), -1 = xato. */
static int parse_args(int argc, char **argv, config_t *cfg)
{
    for (int i = 1; i < argc; i++) {
        const char *arg = argv[i];

        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            return 1;
        } else if (strcmp(arg, "--list") == 0) {
            cfg->list_mode = 1;
        } else if (strcmp(arg, "--no-intro") == 0) {
            cfg->no_intro = 1;
        } else if (strcmp(arg, "--ascii") == 0) {
            cfg->force_ascii = 1;
        } else if (strcmp(arg, "-u") == 0) {
            cfg->only_mine = 1;
        } else if (strcmp(arg, "-i") == 0 && i + 1 < argc) {
            if (parse_double(argv[++i], INTERVAL_MIN, INTERVAL_MAX, &cfg->interval) != 0) {
                fprintf(stderr, "Xato: -i qiymati %.1f..%.1f oralig'ida bo'lishi kerak\n",
                        INTERVAL_MIN, INTERVAL_MAX);
                return -1;
            }
        } else if (strcmp(arg, "-n") == 0 && i + 1 < argc) {
            if (parse_int(argv[++i], 1, MAX_FISH_LIMIT, &cfg->max_fish) != 0) {
                fprintf(stderr, "Xato: -n qiymati 1..%d oralig'ida bo'lishi kerak\n",
                        MAX_FISH_LIMIT);
                return -1;
            }
        } else if (strcmp(arg, "--fps") == 0 && i + 1 < argc) {
            if (parse_int(argv[++i], FPS_MIN, FPS_MAX, &cfg->fps) != 0) {
                fprintf(stderr, "Xato: --fps qiymati %d..%d oralig'ida bo'lishi kerak\n",
                        FPS_MIN, FPS_MAX);
                return -1;
            }
        } else {
            fprintf(stderr, "Xato: noma'lum argument '%s'\n", arg);
            return -1;
        }
    }
    return 0;
}

/* Holatni ps uslubidagi bitta harfga aylantiradi */
static char state_letter(proc_state_t state)
{
    switch (state) {
    case PS_RUNNING:  return 'R';
    case PS_SLEEPING: return 'S';
    case PS_STOPPED:  return 'T';
    case PS_ZOMBIE:   return 'Z';
    default:          return '?';
    }
}

/* qsort uchun: jarayonlarni PID bo'yicha o'sish tartibida solishtiradi */
static int compare_by_pid(const void *a, const void *b)
{
    const proc_info_t *pa = a;
    const proc_info_t *pb = b;

    return (pa->pid > pb->pid) - (pa->pid < pb->pid);
}

/* Jadvalning oxirgi qatori: jami jarayonlar, CPU va RAM */
static void print_list_footer(int shown, int total, double cpu_sum)
{
    unsigned long mem_total = 0, mem_avail = 0;

    printf("\nKo'rsatildi: %d / %d jarayon | CPU: %.0f%%", shown, total,
           cpu_sum / proc_cpu_count());
    if (proc_memory_info(&mem_total, &mem_avail) == 0)
        printf(" | RAM: %.1f / %.1f GB",
               (mem_total - mem_avail) / (1024.0 * 1024.0), mem_total / (1024.0 * 1024.0));
    printf("\n");
}

/* --list rejimi: akvariumsiz, jarayonlarni ps ga o'xshash jadval qilib chiqaradi.
 * CPU% ikki snapshot farqidan hisoblanadi, shuning uchun ular orasida pauza bor. */
static int run_list_mode(const config_t *cfg)
{
    proc_list_t list;
    double      cpu_sum = 0.0;
    int         shown = 0;

    if (proc_snapshot(&list) != 0) {
        fprintf(stderr, "Snapshot olinmadi: %s\n", proc_last_error());
        return 1;
    }
    proc_list_free(&list);
    proc_sleep(LIST_SAMPLE_MS / 1000.0);
    if (proc_snapshot(&list) != 0) {
        fprintf(stderr, "Snapshot olinmadi: %s\n", proc_last_error());
        return 1;
    }

    qsort(list.items, list.count, sizeof(proc_info_t), compare_by_pid);
    printf("%7s %7s %5s %9s %9s %6s %8s %4s %5s  %s\n", "PID", "PPID", "HOLAT", "RSS(MB)",
           "VIRT(MB)", "CPU%", "PF/s", "PRI", "THR", "NOM");
    for (int i = 0; i < list.count; i++) {
        const proc_info_t *p = &list.items[i];

        cpu_sum += p->cpu_percent;
        if (cfg->only_mine && !p->is_mine)
            continue;
        /* PF/s — soniyadagi page fault'lar, PRI — prioritet darajasi (-2..+2) */
        printf("%7d %7d %5c %9.1f %9.1f %6.1f %8.0f %+4d %5d  %s\n", p->pid, p->ppid,
               state_letter(p->state), p->rss_kb / 1024.0, p->vm_kb / 1024.0, p->cpu_percent,
               p->faults_per_sec, p->priority, p->threads, p->name);
        shown++;
    }
    print_list_footer(shown, list.count, cpu_sum);
    proc_list_free(&list);
    return 0;
}

/* Ctrl+C / SIGTERM kelganini bildiruvchi bayroq. Signal handler'da faqat
 * bayroq o'rnatiladi (TZ 5): handler ichida curses chaqirish xavfli. */
static volatile sig_atomic_t quit_requested = 0;

/* SIGINT/SIGTERM handler: faqat bayroq */
static void on_quit_signal(int sig)
{
    (void)sig;
    quit_requested = 1;
}

/* Curses'ni ishga tushiradi: kursor yashirin, tugmalar darhol, kutmasdan keladi */
static void curses_start(void)
{
    initscr();
    cbreak();               /* Enter kutmasdan har bir tugma */
    noecho();               /* bosilgan tugma ekranga chiqmasin */
    keypad(stdscr, TRUE);   /* strelkalar KEY_LEFT kabi keladi */
    nodelay(stdscr, TRUE);  /* getch() kutmaydi: tugma yo'q bo'lsa ERR */
    curs_set(0);            /* kursor yashiriladi (TZ 4.4) */
    mousemask(BUTTON1_CLICKED | BUTTON1_PRESSED, NULL);   /* sichqoncha (bo'lmasa — e'tiborsiz) */
#ifndef PDCURSES
    set_escdelay(25);       /* ncurses Esc'ni standart 1 s kutadi — javob < 50 ms bo'lsin */
#endif
}

/* Terminal o'lchami o'zgardi: curses va akvariumni yangi o'lchamga moslaydi */
static void handle_resize(aquarium_t *aq)
{
    int w, h;

#ifdef PDCURSES
    resize_term(0, 0);      /* PDCurses'da o'lchamni qo'lda yangilash kerak */
#endif
    /* Terminal juda kichik bo'lsa — "kattalashtiring" yozuvi chiqadi, baliqlar
     * joyida qoladi (aks holda hammasi tor maydonga siqilib qolardi) */
    if (!render_screen_ok())
        return;
    render_aquarium_size(&w, &h);
    aquarium_resize(aq, w, h);
}

/* Akvarium rejimining butun holati bitta joyda */
typedef struct {
    aquarium_t aq;
    ui_t       ui;
    config_t  *cfg;
    float      intro_left;     /* introning qolgan vaqti, s (0 — tugagan) */
    int        fps_frames;     /* FPS o'lchash: oxirgi soniyadagi kadrlar */
    double     fps_since;
} app_t;

/* Bosilgan hamma tugmalarni o'qiydi (nodelay — kutmaydi, ERR bo'lsa tugma yo'q) */
static void process_input(app_t *app, double now)
{
    int ch;

    while ((ch = getch()) != ERR) {
        if (ch == KEY_RESIZE) {
            handle_resize(&app->aq);
        } else if (app->intro_left > 0.0f) {
            app->intro_left = 0.0f;                 /* har qanday tugma introni o'tkazib yuboradi */
        } else {
            ui_handle_key(&app->ui, &app->aq, app->cfg, ch, now);
        }
    }
}

/* Bir kadrlik holat yangilanishi: yangi snapshot + animatsiya */
static void update_world(app_t *app, float dt, double now)
{
    snapshot_t snap;

    if (app->intro_left > 0.0f) {
        app->intro_left -= dt;
        aquarium_update(&app->aq, dt);              /* introda ham suv va pufakchalar jonli */
        return;
    }
    if (app->ui.view.paused)
        return;
    /* Snapshot oqimi tayyorlagan natija bo'lsa — olib, akvariumga qo'llaymiz */
    if (sampler_poll(&snap))
        aquarium_sync(&app->aq, &snap);
    aquarium_update(&app->aq, dt * app->ui.view.speed_factor);
    ui_tick(&app->ui, &app->aq, now);
}

/* Kadrni chizadi va terminalga bir marta chiqaradi (wnoutrefresh + doupdate) */
static void draw_world(app_t *app)
{
    if (app->intro_left > 0.0f && render_screen_ok())
        render_intro(&app->aq, 1.0f - app->intro_left / INTRO_TIME);
    else
        render_frame(&app->aq, &app->ui.view);
    wnoutrefresh(stdscr);
    doupdate();
}

/* O'lchangan FPS'ni har soniyada yangilaydi */
static void measure_fps(app_t *app, double now)
{
    app->fps_frames++;
    if (now - app->fps_since >= 1.0) {
        app->ui.view.fps = app->fps_frames / (now - app->fps_since);
        app->fps_frames = 0;
        app->fps_since = now;
    }
}

/* Asosiy sikl: cfg->fps (standart 30), barqaror. Kadr vaqti monoton soat bilan o'lchanadi;
 * uyqu "keyingi kadr vaqti"gacha — ishlov berish qancha vaqt olsa, uyqu shuncha qisqa. */
static void main_loop(app_t *app)
{
    const double frame_time = 1.0 / app->cfg->fps;
    double       last = proc_monotonic_time();
    double       next_frame = last + frame_time;

    app->fps_since = last;
    while (!app->ui.quit && !quit_requested) {
        double now = proc_monotonic_time();
        float  dt = (float)(now - last);

        last = now;
        if (dt > MAX_FRAME_DT)
            dt = MAX_FRAME_DT;                      /* uzoq to'xtalishdan keyin sakramaslik */
        process_input(app, now);
        update_world(app, dt, now);
        draw_world(app);
        measure_fps(app, now);

        now = proc_monotonic_time();
        if (next_frame > now)
            proc_sleep(next_frame - now);
        else if (now - next_frame > frame_time)
            next_frame = now;                       /* juda orqada qoldik — jadvalni qayta boshlaymiz */
        next_frame += frame_time;
    }
}

/* Akvarium rejimi: curses, snapshot oqimi va asosiy sikl */
static int run_aquarium_mode(config_t *cfg)
{
    static app_t app;   /* katta struct — stekda emas */

    memset(&app, 0, sizeof(app));
    app.cfg = cfg;
    ui_init(&app.ui);
    aquarium_init(&app.aq, cfg);
    app.intro_left = cfg->no_intro ? 0.0f : INTRO_TIME;
    app.aq.enter_first = !cfg->no_intro;

    if (sampler_start(cfg->interval) != 0) {
        fprintf(stderr, "Snapshot oqimini ishga tushirib bo'lmadi\n");
        return 1;
    }
    signal(SIGINT, on_quit_signal);
    signal(SIGTERM, on_quit_signal);

    curses_start();
    render_init(cfg->force_ascii);
    handle_resize(&app.aq);
    main_loop(&app);
    endwin();                                       /* terminal holati to'liq tiklanadi */

    sampler_stop();
    aquarium_free(&app.aq);
    return 0;
}

int main(int argc, char **argv)
{
    config_t cfg;
    int      status;

    setlocale(LC_ALL, "");          /* UTF-8 belgilar uchun (ncursesw) */
    srand((unsigned)time(NULL));
    config_set_defaults(&cfg);
    status = parse_args(argc, argv, &cfg);
    if (status != 0) {
        print_usage(argv[0]);
        return status > 0 ? 0 : 2;
    }

    if (proc_init() != 0) {
        fprintf(stderr, "Platforma qatlamini ishga tushirib bo'lmadi: %s\n", proc_last_error());
        return 1;
    }

    status = cfg.list_mode ? run_list_mode(&cfg) : run_aquarium_mode(&cfg);

    proc_shutdown();
    return status;
}
