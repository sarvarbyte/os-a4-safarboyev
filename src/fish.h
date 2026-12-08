/*
 * fish.h — bitta baliq: sprite tanlash, holat va harakat.
 * Har bir baliq bitta jarayonga (PID + nom) mos keladi.
 */
#ifndef FISH_H
#define FISH_H

#include <wchar.h>

#include "config.h"
#include "proc.h"

#define SPRITE_MAX_W   16   /* eng keng sprite (kit) + nol belgi */
#define SPRITE_MAX_H   3    /* eng baland sprite (kit) */

/* Baliq o'lchami darajasi — RSS bo'yicha (TZ 4.2) */
typedef enum {
    FISH_TINY,    /* < 10 MB    */
    FISH_SMALL,   /* 10–100 MB  */
    FISH_MEDIUM,  /* 100–500 MB */
    FISH_WHALE    /* >= 500 MB  */
} fish_size_t;

/* Baliqning hayot bosqichi (animatsiya uchun) */
typedef enum {
    FISH_SWIMMING,   /* oddiy suzish */
    FISH_ENTERING,   /* yangi jarayon: chetdan suzib kirmoqda */
    FISH_DYING,      /* jarayon tugadi: ag'darilib yuzaga ko'tarilmoqda */
    FISH_LEAVING     /* jarayon tirik, lekin ekrandan chiqarildi (filtr/saralash) */
} fish_mode_t;

typedef struct {
    proc_info_t info;        /* jarayonning oxirgi ma'lumoti */
    int         family;      /* oila rangi indeksi, 0..FAMILY_COLORS-1 */
    int         family_pid;  /* oila boshining PID'i */
    int         layer;       /* 0 — orqa qatlam (xira), 1 — oldingi qatlam */
    fish_mode_t mode;
    float       mode_timer;  /* joriy bosqichda o'tgan vaqt */

    float x, y;              /* chap-yuqori burchak, akvarium koordinatalarida (float!) */
    float enter_target_x;    /* kirish animatsiyasi shu x gacha davom etadi */
    float speed;             /* joriy tezlik, katak/s (doim >= 0) */
    int   dir;               /* +1 — o'ngga, -1 — chapga */
    float base_y;            /* to'lqinsimon harakat markazi */
    float target_y;          /* base_y sekin shu chuqurlikka suzadi */
    float wander_timer;      /* yangi chuqurlik tanlashgacha qolgan vaqt */
    float wave_phase, wave_amp, wave_freq;   /* har baliqning o'z sinusoidasi */
    float tail_phase;        /* dum qimirlashi (kadr almashuvi) */
    float turn_timer;        /* > 0 — burilish davom etmoqda */
    float grow_timer;        /* > 0 — o'lcham o'zgarish effekti */
    fish_size_t size;        /* RSS bo'yicha joriy daraja */
    fish_size_t prev_size;   /* o'sish effekti uchun eski daraja */
    int   seen;              /* sinxronlashda: yangi snapshot'da bormi */
    float new_timer;         /* > 0 — yangi jarayon belgisi qolgan vaqt (faqat ekranda sanaladi) */
    int   was_new;           /* 1 — yangi jarayon bo'lib kirgan (tirik ekan ekranda qoladi) */
    int   catching_up;       /* 1 — to'dasidan uzoqda, unga yetib olish uchun tezroq suzmoqda */
    float fault_timer;       /* page fault pufakchasi uchun yig'ilgan "ulush" (>= 1 — pufak chiqadi) */

    /* So'nggi HIST_LEN snapshot tarixi (ma'lumot panelidagi grafik uchun), eskisi boshida */
    float         cpu_hist[HIST_LEN];
    unsigned long rss_hist[HIST_LEN];
    int           hist_len;
} fish_t;

/* Akvariumning suzish maydoni: fish_update chegaralar uchun ishlatadi */
typedef struct {
    int   width;             /* kenglik, katak */
    float top;               /* baliq chiqa oladigan eng yuqori qator */
    float bottom;            /* eng pastki qator (qum ustida) */
    unsigned long depth_lo_kb;   /* shu RSS — eng tepada (ekrandagi eng kichik baliq) */
    unsigned long depth_hi_kb;   /* shu RSS — eng pastda (ekrandagi eng katta baliq) */
} swim_area_t;

fish_size_t fish_size_from_rss(unsigned long rss_kb);
float fish_depth_fraction(unsigned long rss_kb, unsigned long lo_kb, unsigned long hi_kb);
float fish_depth_y(const fish_t *f, const swim_area_t *area);

void  fish_init(fish_t *f, const proc_info_t *p, int family, int family_pid,
                const swim_area_t *area, int entering);
void  fish_set_info(fish_t *f, const proc_info_t *p);
void  fish_mark_new(fish_t *f, const swim_area_t *area);
void  fish_turn_around(fish_t *f);
void  fish_start_dying(fish_t *f);
void  fish_start_leaving(fish_t *f);
void  fish_update(fish_t *f, float dt, const swim_area_t *area);
int   fish_is_gone(const fish_t *f);
int   fish_is_selectable(const fish_t *f);

int   fish_width(const fish_t *f);
int   fish_height(const fish_t *f);
int   fish_sprite_row(const fish_t *f, int row, int unicode, wchar_t *out);
float fish_fade(const fish_t *f);

#endif /* FISH_H */
