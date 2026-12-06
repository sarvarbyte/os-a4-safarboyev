/*
 * main.c — dasturga kirish nuqtasi: buyruq qatori argumentlarini o'qiydi,
 * platforma qatlamini ishga tushiradi va kerakli rejimni (--list yoki akvarium)
 * boshlaydi.
 */
#include <curses.h>
#include <locale.h>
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

/* Qisqa yordam matnini chiqaradi */
static void print_usage(const char *prog)
{
    printf("Foydalanish: %s [-i SONIYA] [-n MAX_BALIQ] [-u] [--list] [--no-intro] [--ascii] [--help]\n", prog);
    printf("  -i %.1f      yangilanish oralig'i (%.1f..%.1f)\n",
           DEFAULT_INTERVAL, INTERVAL_MIN, INTERVAL_MAX);
    printf("  -n %d       ekrandagi baliqlar chegarasi (1..%d)\n",
           DEFAULT_MAX_FISH, MAX_FISH_LIMIT);
    printf("  -u          faqat o'z jarayonlarim\n");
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
    printf("%7s %7s %5s %9s %6s %5s  %s\n", "PID", "PPID", "HOLAT", "RSS(MB)", "CPU%", "THR", "NOM");
    for (int i = 0; i < list.count; i++) {
        const proc_info_t *p = &list.items[i];

        cpu_sum += p->cpu_percent;
        if (cfg->only_mine && !p->is_mine)
            continue;
        printf("%7d %7d %5c %9.1f %6.1f %5d  %s\n", p->pid, p->ppid, state_letter(p->state),
               p->rss_kb / 1024.0, p->cpu_percent, p->threads, p->name);
        shown++;
    }
    print_list_footer(shown, list.count, cpu_sum);
    proc_list_free(&list);
    return 0;
}

/* Curses'ni ishga tushiradi: kursor yashirin, tugmalar darhol keladi */
static void curses_start(void)
{
    initscr();
    cbreak();               /* Enter kutmasdan har bir tugma */
    noecho();               /* bosilgan tugma ekranga chiqmasin */
    keypad(stdscr, TRUE);   /* strelkalar KEY_LEFT kabi keladi */
    curs_set(0);            /* kursor yashiriladi (TZ 4.4) */
}

/* Terminal o'lchami o'zgardi: curses va akvariumni yangi o'lchamga moslaydi */
static void handle_resize(aquarium_t *aq)
{
    int w, h;

#ifdef PDCURSES
    resize_term(0, 0);      /* PDCurses'da o'lchamni qo'lda yangilash kerak */
#endif
    render_aquarium_size(&w, &h);
    if (w > 0 && h > SAND_ROWS + 2)
        aquarium_resize(aq, w, h);
}

/* Akvarium rejimi — 3-bosqich: statik akvarium (sahna bir marta chiziladi) */
static int run_aquarium_mode(config_t *cfg)
{
    aquarium_t aq;
    snapshot_t snap;
    view_t     view = { 0, 0, 0, 1.0f, NULL };
    int        ch;

    /* CPU% uchun ikki snapshot kerak (birinchisida CPU = 0) */
    if (snapshot_take(&snap) != 0) {
        fprintf(stderr, "Snapshot olinmadi: %s\n", proc_last_error());
        return 1;
    }
    snapshot_free(&snap);
    proc_sleep(LIST_SAMPLE_MS / 1000.0);
    if (snapshot_take(&snap) != 0) {
        fprintf(stderr, "Snapshot olinmadi: %s\n", proc_last_error());
        return 1;
    }

    curses_start();
    render_init(cfg->force_ascii);
    aquarium_init(&aq, cfg);
    handle_resize(&aq);
    aquarium_sync(&aq, &snap);

    do {
        render_frame(&aq, &view);
        wnoutrefresh(stdscr);
        doupdate();
        ch = getch();
        if (ch == KEY_RESIZE)
            handle_resize(&aq);
    } while (ch != 'q' && ch != 'Q');

    endwin();
    aquarium_free(&aq);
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
