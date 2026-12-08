/*
 * aquarium.h — baliqlar ro'yxati, snapshot bilan sinxronlash va "fizika"
 * (baliqlar, pufakchalar, suv o'tlari, qum).
 */
#ifndef AQUARIUM_H
#define AQUARIUM_H

#include "config.h"
#include "eventlog.h"
#include "fish.h"
#include "snapshot.h"

/* Qum katagining turi — render.c uni belgi va rangga aylantiradi */
typedef enum {
    SAND_LIGHT,   /* ░ */
    SAND_DARK,    /* ▒ */
    SAND_DOT,     /* . */
    SAND_COLON,   /* : */
    SAND_ROCK,    /* ◆ tosh */
    SAND_SHELL    /* @ chig'anoq */
} sand_kind_t;

/* Pufakcha: pastdan ko'tariladi, yuzada yoriladi */
typedef struct {
    float x, y;
    float start_y;     /* paydo bo'lgan joy: ko'tarilgan masofaga qarab kattalashadi */
    float speed;
    float phase;       /* chapga-o'ngga tebranish fazasi */
    float pop_timer;   /* < 0 — ko'tarilmoqda, >= 0 — yorilmoqda */
    int   fault;       /* 1 — page fault pufakchasi (baliq og'zidan, sariq) */
} bubble_t;

/* Qumdan o'sib chiqqan, tebranib turuvchi suv o'ti */
typedef struct {
    int   x;
    int   height;
    float phase;       /* har o'tning o'z fazasi */
    int   tone;        /* yashilning 2 tusidan qaysi biri */
} plant_t;

typedef struct {
    fish_t        *fish;
    int            fish_count;
    int            fish_capacity;

    bubble_t       bubbles[MAX_BUBBLES];
    int            bubble_count;
    float          bubble_timer;
    float          trail_timer;

    plant_t        plants[PLANT_MAX];
    int            plant_count;
    unsigned char *sand;          /* SAND_ROWS × width ta sand_kind_t */

    int            width;         /* akvarium maydoni: 0-qator — suv yuzasi, */
    int            height;        /* oxirgi SAND_ROWS qator — qum */
    double         time;          /* animatsiya vaqti, s */
    float          storm;         /* to'lqin kuchi 0..1; CPU yuklamasiga bog'liq */
    unsigned long  depth_lo_kb;   /* chuqurlik shkalasi: shu RSS — eng tepada */
    unsigned long  depth_hi_kb;   /*                      shu RSS — eng pastda */

    proc_list_t    procs;         /* oxirgi snapshot, PID bo'yicha saralangan */
    int            synced;        /* kamida bitta snapshot olinganmi */
    int            enter_first;   /* intro bo'lsa: birinchi baliqlar ham chetdan suzib kiradi */
    int            total_count;   /* hamma jarayonlar */
    int            visible_count; /* ekranga tanlanganlar */
    double         cpu_total;     /* butun tizim CPU %, 0..100 */
    unsigned long  mem_total_kb;
    unsigned long  mem_avail_kb;

    eventlog_t     log;
    int            selected_pid;  /* 0 — hech narsa tanlanmagan */
    const config_t *cfg;
} aquarium_t;

void   aquarium_init(aquarium_t *aq, const config_t *cfg);
void   aquarium_free(aquarium_t *aq);
void   aquarium_resize(aquarium_t *aq, int width, int height);
void   aquarium_sync(aquarium_t *aq, snapshot_t *snap);
void   aquarium_update(aquarium_t *aq, float dt);
void   aquarium_swim_area(const aquarium_t *aq, swim_area_t *area);fish_t *aquarium_find_fish(aquarium_t *aq, int pid);
const proc_info_t *aquarium_find_proc(const aquarium_t *aq, int pid);

#endif /* AQUARIUM_H */
