/*
 * render.h — curses orqali chizish: suv, o'tlar, pufakchalar, baliqlar, panellar.
 * Hech qachon erase() chaqirilmaydi: har kadrda har bir katak ustidan chiziladi,
 * curses esa terminalga faqat o'zgargan kataklarni yuboradi — miltillash yo'q.
 */
#ifndef RENDER_H
#define RENDER_H

#include "aquarium.h"

/* Chizish uchun UI holati (ui.c boshqaradi, render.c faqat o'qiydi) */
typedef struct {
    int         show_info;     /* Enter: o'ngdagi ma'lumot paneli */
    int         show_help;     /* h: yordam oynasi */
    int         paused;        /* p: pauza */
    float       speed_factor;  /* +/-: animatsiya tezligi */
    const char *prompt;        /* tasdiqlash yoki filtr so'rovi (NULL — yo'q) */
    double      fps;           /* o'lchangan kadrlar tezligi (yordam oynasida) */
    /* Ikra menyusi (n): menu_count > 0 bo'lsa markazda ro'yxat chiziladi */
    const char *menu_items[MENU_MAX];
    int         menu_count;
    int         menu_sel;      /* tanlangan qator (0 dan) */
    /* "Natija" oynasi: ikra bolasi tugagach nima bo'lgani (show_result = 0 — yo'q) */
    int         show_result;
    char        result_title[RESULT_LEN];
    char        result_text[RESULT_LINES][RESULT_LEN];
    /* "Ishlamoqda" oynasi (yuqori o'ng burchak): hozir ishlayotgan ikra bolalari.
     * ui_tick har kadrda to'ldiradi; progress < 0 — vaqti oldindan noma'lum */
    int         run_count;
    char        run_title[RUN_SHOW_MAX][RESULT_LEN];   /* "Ping (PID 123)" */
    char        run_timer[RUN_SHOW_MAX][32];           /* "qoldi 3 s" */
    const char *run_doing[RUN_SHOW_MAX];               /* hozir nima bo'lyapti */
    float       run_progress[RUN_SHOW_MAX];            /* 0..1 */
} view_t;

void render_init(int force_ascii);
int  render_unicode(void);
int  render_screen_ok(void);
void render_aquarium_size(int *width, int *height);
void render_frame(const aquarium_t *aq, const view_t *view);
void render_intro(const aquarium_t *aq, float progress);
int  render_fish_at(const aquarium_t *aq, int screen_y, int screen_x);
const char *render_priority_name(int level);   /* "past", "normal", "yuqori" ... */

#endif /* RENDER_H */
