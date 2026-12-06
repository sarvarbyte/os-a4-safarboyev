/*
 * ui.c — foydalanuvchi bilan muloqot: tugmalar, baliq tanlash, kill/stop/continue
 * va xavfsizlik qoidalari (PID 0/1, dasturning o'zi va otasiga signal rad etiladi).
 */
#include "ui.h"

#include <curses.h>
#include <stdio.h>
#include <string.h>

#include "snapshot.h"

/* UI holatini boshlang'ich qiymatlarga keltiradi */
void ui_init(ui_t *ui)
{
    memset(ui, 0, sizeof(*ui));
    ui->view.speed_factor = 1.0f;
}

/* Animatsiya tezligini o'zgartiradi (+/-), chegaralar ichida */
static void change_speed(ui_t *ui, float factor)
{
    float s = ui->view.speed_factor * factor;

    if (s < SPEED_FACTOR_MIN) s = SPEED_FACTOR_MIN;
    if (s > SPEED_FACTOR_MAX) s = SPEED_FACTOR_MAX;
    ui->view.speed_factor = s;
}

/* Oddiy rejimdagi tugmalar */
static void handle_normal_key(ui_t *ui, int ch)
{
    switch (ch) {
    case 'q': case 'Q':
        ui->quit = 1;
        break;
    case 'p':
        ui->view.paused = !ui->view.paused;
        sampler_set_paused(ui->view.paused);   /* pauzada snapshot ham olinmaydi */
        break;
    case '+': case '=':
        change_speed(ui, 1.25f);
        break;
    case '-': case '_':
        change_speed(ui, 0.8f);
        break;
    case 'h': case 'H': case '?':
        ui->view.show_help = !ui->view.show_help;
        break;
    case 27:                                     /* Esc — oynalarni yopish */
        ui->view.show_help = 0;
        break;
    default:
        break;
    }
}

/* Bitta tugmani qayta ishlaydi */
void ui_handle_key(ui_t *ui, aquarium_t *aq, config_t *cfg, int ch, double now)
{
    (void)aq;
    (void)cfg;
    (void)now;
    if (ch == 3) {                               /* Ctrl+C (raw rejimda tugma sifatida keladi) */
        ui->quit = 1;
        return;
    }
    handle_normal_key(ui, ch);
}

/* Har kadrda chaqiriladi: vaqtga bog'liq UI ishlari (6-bosqichda kengayadi) */
void ui_tick(ui_t *ui, aquarium_t *aq, double now)
{
    (void)ui;
    (void)aq;
    (void)now;
}
