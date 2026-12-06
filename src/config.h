/*
 * config.h — dastur sozlamalari (struct) va barcha nomlangan konstantalar.
 * Kodda "sehrli sonlar" o'rniga shu yerdagi nomlar ishlatiladi.
 */
#ifndef CONFIG_H
#define CONFIG_H

/* ---- Buyruq qatori argumentlarining standart qiymatlari va chegaralari ---- */
#define DEFAULT_INTERVAL     1.0   /* snapshot oralig'i, soniya */
#define INTERVAL_MIN         0.2
#define INTERVAL_MAX         10.0
#define DEFAULT_MAX_FISH     60    /* ekrandagi baliqlar chegarasi */
#define MAX_FISH_LIMIT       500   /* -n uchun yuqori chegara */

/* ---- Animatsiya ---- */
#define TARGET_FPS           30    /* kadrlar soni / soniya */

/* ---- Terminal ---- */
#define MIN_COLS             80    /* minimal terminal kengligi */
#define MIN_ROWS             24    /* minimal terminal balandligi */

/* ---- Baliq o'lchami darajalari (RSS chegaralari, KB) ---- */
#define RSS_SMALL_KB         (10UL * 1024)    /* < 10 MB  — mayda */
#define RSS_MEDIUM_KB        (100UL * 1024)   /* < 100 MB — kichik */
#define RSS_WHALE_KB         (500UL * 1024)   /* < 500 MB — o'rta, undan katta — kit */

/* ---- --list rejimi ---- */
#define LIST_SAMPLE_MS       500   /* CPU% uchun ikki snapshot orasidagi pauza */

/* Saralash rejimi: qaysi baliqlar ekranga chiqadi */
typedef enum {
    SORT_BY_RSS,
    SORT_BY_CPU
} sort_mode_t;

/* Dastur sozlamalari — main.c argumentlardan to'ldiradi */
typedef struct {
    double      interval;    /* -i: snapshot oralig'i, soniya */
    int         max_fish;    /* -n: ekrandagi baliqlar chegarasi */
    int         only_mine;   /* -u: faqat o'z jarayonlarim */
    int         list_mode;   /* --list: akvariumsiz jadval rejimi */
    int         no_intro;    /* --no-intro: introni o'tkazib yuborish */
    sort_mode_t sort_mode;   /* RSS yoki CPU bo'yicha saralash */
} config_t;

#endif /* CONFIG_H */
