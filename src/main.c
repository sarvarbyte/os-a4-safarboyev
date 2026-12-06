/*
 * main.c — dasturga kirish nuqtasi: buyruq qatori argumentlarini o'qiydi,
 * platforma qatlamini ishga tushiradi va kerakli rejimni (--list yoki akvarium)
 * boshlaydi.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aquarium.h"
#include "config.h"
#include "eventlog.h"
#include "proc.h"

/* Qisqa yordam matnini chiqaradi */
static void print_usage(const char *prog)
{
    printf("Foydalanish: %s [-i SONIYA] [-n MAX_BALIQ] [-u] [--list] [--no-intro] [--help]\n", prog);
    printf("  -i %.1f      yangilanish oralig'i (%.1f..%.1f)\n",
           DEFAULT_INTERVAL, INTERVAL_MIN, INTERVAL_MAX);
    printf("  -n %d       ekrandagi baliqlar chegarasi (1..%d)\n",
           DEFAULT_MAX_FISH, MAX_FISH_LIMIT);
    printf("  -u          faqat o'z jarayonlarim\n");
    printf("  --list      akvariumsiz: jarayonlarni jadval qilib chiqaradi (ps ga o'xshash)\n");
    printf("  --no-intro  boshlang'ich introni o'tkazib yuborish\n");
    printf("  --help      shu yordam\n");
}

/* Sozlamalarni standart qiymatlar bilan to'ldiradi */
static void config_set_defaults(config_t *cfg)
{
    cfg->interval  = DEFAULT_INTERVAL;
    cfg->max_fish  = DEFAULT_MAX_FISH;
    cfg->only_mine = 0;
    cfg->list_mode = 0;
    cfg->no_intro  = 0;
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

/* --list rejimi: jarayonlarni jadval qilib chiqaradi (2-bosqichda to'ldiriladi) */
static int run_list_mode(const config_t *cfg)
{
    proc_list_t list;

    (void)cfg;
    if (proc_snapshot(&list) != 0) {
        fprintf(stderr, "Snapshot olinmadi: %s\n", proc_last_error());
        return 1;
    }
    printf("Jarayonlar soni: %d\n", list.count);
    proc_list_free(&list);
    return 0;
}

/* Akvarium rejimi (3-bosqichdan boshlab haqiqiy animatsiya) */
static int run_aquarium_mode(const config_t *cfg)
{
    eventlog_t log;

    eventlog_init(&log);
    eventlog_add(&log, EV_NEW, "akvarium ishga tushdi (PID %d)", proc_self_pid());

    printf("AKVARIUM — %s\n", aquarium_stage());
    printf("  interval   : %.1f s\n", cfg->interval);
    printf("  max baliq  : %d\n", cfg->max_fish);
    printf("  faqat meniki: %s\n", cfg->only_mine ? "ha" : "yo'q");
    printf("  intro      : %s\n", cfg->no_intro ? "o'chiq" : "yoqiq");
    printf("  o'z PID    : %d\n", proc_self_pid());
    printf("  CPU soni   : %d\n", proc_cpu_count());
    printf("  jurnal     : %s\n", eventlog_get(&log, 0)->text);
    return 0;
}

int main(int argc, char **argv)
{
    config_t cfg;
    int      status;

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
