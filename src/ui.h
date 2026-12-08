/*
 * ui.h — klaviatura/sichqoncha, baliq tanlash, tasdiqlash oynalari.
 */
#ifndef UI_H
#define UI_H

#include "aquarium.h"
#include "render.h"

/* UI qaysi rejimda: oddiy yoki biror so'rov kutilmoqda */
typedef enum {
    UI_NORMAL,
    UI_CONFIRM_KILL,    /* "... tugatilsinmi? [y/n]" */
    UI_CONFIRM_FORCE,   /* SIGTERM'dan keyin ham tirik: "SIGKILL yuborilsinmi? [y/n]" */
    UI_FILTER,          /* "/" — nom bo'yicha filtr kiritilmoqda */
    UI_SPAWN_MENU,      /* "n" — ikra menyusi: tayyor demolar yoki o'z buyrug'ingiz */
    UI_SPAWN            /* ikra: buyruq qo'lda kiritilmoqda */
} ui_mode_t;

/* Akvarium ishga tushirgan bola: tugaganda "Natija" oynasi uchun kerak */
typedef struct {
    int         pid;            /* 0 — bo'sh joy */
    double      started;        /* ishga tushgan vaqt (soniya) */
    char        label[64];      /* demo nomi yoki qo'lda yozilgan buyruq */
    const proc_demo_t *demo;    /* qaysi demo: izohi, kutilgan vaqti, "nima bo'lyapti" matni */
    int         killed;         /* 1 — uni foydalanuvchi k tugmasi bilan tugatgan */
} spawn_record_t;

typedef struct {
    view_t    view;               /* render.c ga uzatiladigan holat */
    ui_mode_t mode;
    int       quit;               /* 1 — dasturdan chiqish */
    int       target_pid;         /* tasdiqlanayotgan amal nishoni */
    char      target_name[64];
    double    kill_sent_at;       /* SIGTERM yuborilgan vaqt (0 — yo'q) */
    int       kill_pid;
    char      prompt[160];
    char      edit[EDIT_LEN];          /* kiritilayotgan matn (filtr yoki ikra buyrug'i) */
    spawn_record_t children[SPAWN_TRACK_MAX]; /* ikra bolalari */
    double    result_until;       /* "Natija" oynasi shu vaqtgacha ko'rinadi */
} ui_t;

void ui_init(ui_t *ui);
void ui_handle_key(ui_t *ui, aquarium_t *aq, config_t *cfg, int ch, double now);
void ui_tick(ui_t *ui, aquarium_t *aq, double now);

#endif /* UI_H */
