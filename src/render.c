/*
 * render.c — akvariumni ekranga chizish (curses API).
 * Miltillamaslik: erase() ishlatilmaydi — har kadrda butun akvarium ustidan
 * chiziladi, keyin main.c wnoutrefresh + doupdate qiladi va curses terminalga
 * faqat o'zgargan kataklarni yuboradi. 256 rang asosiy, 8 rang — fallback.
 */
#include "render.h"

#include <curses.h>
#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* ---------------------------- Palitra ----------------------------
 * Mantiqiy rang nomlari; har biri 256 va 8 rangli terminal uchun alohida qiymatga ega. */
enum {
    C_WATER0, C_WATER1, C_WATER2, C_WATER3, C_WATER4, C_WATER5,
    C_RAY0, C_RAY1, C_RAY2, C_RAY3, C_RAY4, C_RAY5,
    C_WAVE1, C_WAVE2,
    C_SAND_TOP_BG, C_SAND_DEEP_BG, C_SAND_LIGHT, C_SAND_DARK, C_SAND_DOT, C_ROCK, C_SHELL,
    C_CAUSTIC,
    C_PLANT0, C_PLANT1, C_BUBBLE, C_FAULT_BUBBLE,
    C_FAM0, C_FAM1, C_FAM2, C_FAM3, C_FAM4, C_FAM5,
    C_DIM0, C_DIM1, C_DIM2, C_DIM3, C_DIM4, C_DIM5,
    C_ICE, C_ICE_MARK, C_ZOMBIE, C_LABEL,
    C_NEW, C_NEW_FISH, C_HALO_NEW, C_HALO_DEAD, C_SCALE, C_LINK_PARENT, C_LINK_CHILD,
    C_PANEL_BG, C_PANEL_FG, C_BORDER, C_TITLE, C_GOOD, C_BAD, C_WARN, C_BAR_EMPTY, C_MUTED,
    C_INTRO0, C_INTRO1,
    C_COUNT
};

/* xterm-256 palitrasi: suv och moviydan to'q ko'kka, baliqlar unga kontrast */
static const short PALETTE_256[C_COUNT] = {
    32, 31, 25, 24, 18, 17,            /* suv gradienti (yuqoridan pastga) */
    38, 32, 31, 25, 24, 18,            /* nur: har qatlamdan bir pog'ona och */
    195, 117,                          /* to'lqinlar */
    137, 94, 180, 136, 223, 247, 217,  /* qum, tosh, chig'anoq */
    229,                               /* qumdagi yorug'lik jilosi (kaustika) */
    34, 28, 153, 215,                  /* o'tlar (2 tus), pufakcha, page fault pufakchasi (sariq) */
    226, 214, 213, 154, 203, 195,      /* oilalar: sariq, to'q sariq, pushti, yashil-sariq, qizil, oq-moviy */
    178, 172, 170, 112, 167, 152,      /* orqa qatlam uchun xiraroq tuslar */
    123, 231, 248, 252,                /* muz, muz belgisi, zombi, yorliq */
    231, 231, 28, 124,                 /* yangi/tugagan jarayon: oq yorliq va miltillash, yashil va qizil maydon */
    152,                               /* chuqurlik (RAM) o'lchov chizig'i */
    220, 159,                          /* tanlangan baliqdan: otasiga (sariq) va bolalariga (moviy) chiziq */
    235, 252, 74, 220, 77, 203, 220, 240, 245,   /* panellar */
    226, 214,                          /* intro */
};

/* 8 rangli terminal uchun soddalashtirilgan palitra */
static const short PALETTE_8[C_COUNT] = {
    COLOR_BLUE, COLOR_BLUE, COLOR_BLUE, COLOR_BLUE, COLOR_BLUE, COLOR_BLUE,
    COLOR_BLUE, COLOR_BLUE, COLOR_BLUE, COLOR_BLUE, COLOR_BLUE, COLOR_BLUE,
    COLOR_WHITE, COLOR_CYAN,
    COLOR_YELLOW, COLOR_YELLOW, COLOR_WHITE, COLOR_BLACK, COLOR_WHITE, COLOR_WHITE, COLOR_MAGENTA,
    COLOR_WHITE,
    COLOR_GREEN, COLOR_GREEN, COLOR_CYAN, COLOR_YELLOW,
    COLOR_YELLOW, COLOR_RED, COLOR_MAGENTA, COLOR_GREEN, COLOR_WHITE, COLOR_CYAN,
    COLOR_YELLOW, COLOR_RED, COLOR_MAGENTA, COLOR_GREEN, COLOR_WHITE, COLOR_CYAN,
    COLOR_CYAN, COLOR_WHITE, COLOR_WHITE, COLOR_WHITE,
    COLOR_WHITE, COLOR_WHITE, COLOR_GREEN, COLOR_RED, COLOR_CYAN, COLOR_YELLOW, COLOR_CYAN,
    COLOR_BLACK, COLOR_WHITE, COLOR_CYAN, COLOR_YELLOW, COLOR_GREEN, COLOR_RED, COLOR_YELLOW,
    COLOR_WHITE, COLOR_WHITE,
    COLOR_YELLOW, COLOR_YELLOW,
};

/* Rang juftlari keshi: pair_table[fg][bg] — curses juft raqami (0 = hali yo'q).
 * Juftlar kerak bo'lganda yaratiladi, keyin jadvaldan bir zumda olinadi. */
#define MAX_COLOR_INDEX 256
static short pair_table[MAX_COLOR_INDEX][MAX_COLOR_INDEX];
static int   next_pair = 1;

static int use_unicode = 1;    /* UTF-8 sprite'lar yoki ASCII fallback */
static int use_color   = 0;    /* terminal ranglarni qo'llaydimi */
static int use_256     = 0;    /* 256 rangli rejim */

/* Aniq "o'lchamdagi" ekran tuzilmasi */
static int aq_top, aq_height, aq_width;

/* ---------------------------- Asosiy yordamchilar ---------------------------- */

/* Mantiqiy rang nomini terminal rang raqamiga aylantiradi */
static short color_of(int id)
{
    return use_256 ? PALETTE_256[id] : PALETTE_8[id];
}

/* (fg, bg) uchun curses rang juftini qaytaradi; kerak bo'lsa yaratadi */
static short get_pair(int fg_id, int bg_id)
{
    short fg = color_of(fg_id), bg = color_of(bg_id);

    if (!use_color)
        return 0;
    if (pair_table[fg][bg] == 0) {
        if (next_pair >= COLOR_PAIRS)
            return 0;                 /* juftlar tugadi — standart rang */
        init_pair((short)next_pair, fg, bg);
        pair_table[fg][bg] = (short)next_pair++;
    }
    return pair_table[fg][bg];
}

/* Bitta katakni chizadi: belgi + rang + atribut */
static void put_cell(int y, int x, wchar_t ch, int fg_id, int bg_id, attr_t attr)
{
    cchar_t cc;
    wchar_t text[2] = { ch, L'\0' };

    if (y < 0 || y >= LINES || x < 0 || x >= COLS)
        return;
    if (!use_color && fg_id >= C_FAM0 && fg_id <= C_DIM5)
        attr |= A_BOLD;               /* rangsiz terminalda baliqlar qalin */
    setcchar(&cc, text, attr, get_pair(fg_id, bg_id), NULL);
    mvadd_wch(y, x, &cc);
}

/* ASCII matnni max_w katakdan oshirmay chizadi; qaytaradi: chizilgan kenglik.
 * Matnlar ataylab faqat ASCII (o'zbekcha apostrof ham ASCII '); boshqa bayt '?' bo'ladi. */
static int put_text(int y, int x, const char *s, int max_w, int fg_id, int bg_id, attr_t attr)
{
    int n = 0;

    for (; s[n] != '\0' && n < max_w; n++) {
        unsigned char c = (unsigned char)s[n];

        put_cell(y, x + n, c < 128 ? (wchar_t)c : L'?', fg_id, bg_id, attr);
    }
    return n;
}

/* Unicode/ASCII juftligidan birini tanlaydi */
static wchar_t glyph(wchar_t unicode, wchar_t ascii)
{
    return use_unicode ? unicode : ascii;
}

/* Curses ranglarini tayyorlaydi va Unicode mavjudligini aniqlaydi */
void render_init(int force_ascii)
{
#ifdef PDCURSES
    /* Windows: PDCurses WIDE=Y UTF8=Y bilan yig'ilgan — Unicode doim bor */
    use_unicode = !force_ascii;
#else
    /* Linux: locale UTF-8 bo'lsagina Unicode sprite'lar */
    const char *loc = setlocale(LC_CTYPE, NULL);

    use_unicode = !force_ascii && loc != NULL &&
                  (strstr(loc, "UTF-8") || strstr(loc, "utf8") || strstr(loc, "UTF8") ||
                   strstr(loc, "utf-8"));
#endif
    use_color = has_colors();
    if (use_color) {
        start_color();
        use_256 = (COLORS >= 256);
    }
    memset(pair_table, 0, sizeof(pair_table));
    next_pair = 1;
}

/* Unicode rejimi yoqilganmi */
int render_unicode(void)
{
    return use_unicode;
}

/* Ekran tuzilmasini hisoblaydi; terminal yetarli kattami */
int render_screen_ok(void)
{
    aq_top    = STATUS_HEIGHT;
    aq_height = LINES - STATUS_HEIGHT - LOG_HEIGHT;
    aq_width  = COLS;
    return COLS >= MIN_COLS && LINES >= MIN_ROWS;
}

/* Akvarium maydoni o'lchami (status va jurnal panellari orasida) */
void render_aquarium_size(int *width, int *height)
{
    render_screen_ok();
    *width  = aq_width;
    *height = aq_height;
}

/* ---------------------------- Suv ---------------------------- */

/* Suv qatori uchun gradient qatlami (0 — eng och, WATER_LAYERS-1 — eng to'q) */
static int water_layer(const aquarium_t *aq, int row)
{
    int water_rows = aq->height - SAND_ROWS;
    int layer = row * WATER_LAYERS / (water_rows > 0 ? water_rows : 1);

    return layer >= WATER_LAYERS ? WATER_LAYERS - 1 : layer;
}

/* Nurlarning suv yuzasidagi x koordinatasi — har kadrda bir marta hisoblanadi
 * (har katak uchun sinf chaqirmaslik uchun) */
static float ray_top_x[RAY_COUNT];

/* Nurlar pozitsiyasini joriy vaqt bo'yicha yangilaydi: ular sekin chapga-o'ngga siljiydi */
static void update_rays(const aquarium_t *aq)
{
    for (int i = 0; i < RAY_COUNT; i++)
        ray_top_x[i] = aq->width * (0.18f + 0.32f * i) +
                       sinf((float)aq->time * 0.07f + i * 1.7f) * aq->width * 0.06f;
}

/* Katakning qancha qismi yorug'lik nuri ichida: 0.0 (yo'q) .. 1.0 (to'liq).
 * Nurlar suv yuzasidan pastga qiya tushadi va sekin siljiydi. Nur chegarasi katak
 * ichida bo'lsa — qisman qoplanadi; draw_water buni ░ ▒ belgilar bilan chizadi,
 * shuning uchun nur butun katakka sakramay, silliq siljiydi. Pastki uchdan birida
 * nur asta so'nadi. */
static float ray_coverage(const aquarium_t *aq, int row, int x)
{
    int   fade_row = (aq->height - SAND_ROWS) * 3 / 4;   /* shu qatordan pastda nur yo'q */
    int   fade_start = fade_row * 2 / 3;                  /* shu qatordan so'na boshlaydi */
    float best = 0.0f;

    if (row >= fade_row)
        return 0.0f;
    for (int i = 0; i < RAY_COUNT; i++) {
        float left  = ray_top_x[i] - row * 0.7f;
        float right = left + ((i % 2 == 0) ? 4.0f : 3.0f);
        /* [x, x+1) katak bilan [left, right) nurning kesishmasi uzunligi */
        float a = left > x ? left : (float)x;
        float b = right < x + 1 ? right : (float)(x + 1);
        float c = b - a;

        if (c > best)
            best = c;
    }
    if (row > fade_start)                                 /* chuqurlikda chiziqli so'nish */
        best *= 1.0f - (float)(row - fade_start) / (float)(fade_row - fade_start);
    return best;
}

/* Katak nur ichida deb hisoblanadimi (yarmidan ko'pi yoritilgan) */
static int in_light_ray(const aquarium_t *aq, int row, int x)
{
    return ray_coverage(aq, row, x) >= 0.5f;
}

/* ---- Hodisa maydonlari ("halo") ----
 * Yangi jarayon baliqi atrofi yashil, tugagan (yuzaga ko'tarilayotgan) baliq atrofi
 * qizil to'rtburchak bilan bo'yaladi — hodisa uzoqdan ham ko'rinsin. Har kadrda
 * bir marta hisoblanadi; water_bg ularni oddiy suv fonidan ustun qo'yadi, shuning
 * uchun baliq, yorliq va pufakchalar ham shu fonda chiziladi. */
#define MAX_HALOS 32
#define HALO_PAD_X 2      /* baliqdan chap/o'ngga qancha katak */
#define HALO_PAD_Y 1      /* tepa/pastga qancha qator (tepadagi qatorda yorliq turadi) */

typedef struct {
    int x0, y0, x1, y1;   /* akvarium koordinatalari, chegaralar kiradi */
    int color;            /* C_HALO_NEW yoki C_HALO_DEAD */
} halo_t;

static halo_t halos[MAX_HALOS];
static int    halo_count;

/* Joriy kadr uchun hodisa maydonlarini yig'adi */
static void update_halos(const aquarium_t *aq)
{
    int bottom = aq->height - SAND_ROWS - 1;

    halo_count = 0;
    for (int i = 0; i < aq->fish_count && halo_count < MAX_HALOS; i++) {
        const fish_t *f = &aq->fish[i];
        halo_t       *h = &halos[halo_count];
        int           x = (int)lroundf(f->x), y = (int)lroundf(f->y);

        if (f->mode == FISH_DYING && !fish_is_gone(f))
            h->color = C_HALO_DEAD;
        else if (f->new_timer > 0.0f && fish_is_selectable(f))
            h->color = C_HALO_NEW;
        else
            continue;
        h->x0 = x - HALO_PAD_X;
        h->x1 = x + fish_width(f) - 1 + HALO_PAD_X;
        h->y0 = y - HALO_PAD_Y < 0 ? 0 : y - HALO_PAD_Y;
        h->y1 = y + fish_height(f) - 1 + HALO_PAD_Y;
        if (h->y1 > bottom)
            h->y1 = bottom;
        if (h->x1 >= 0 && h->x0 < aq->width)       /* ekrandan tashqaridagisi kerak emas */
            halo_count++;
    }
}

/* (row, x) qaysi hodisa maydoni ichida: rang yoki -1 */
static int halo_at(int row, int x)
{
    for (int i = 0; i < halo_count; i++)
        if (row >= halos[i].y0 && row <= halos[i].y1 && x >= halos[i].x0 && x <= halos[i].x1)
            return halos[i].color;
    return -1;
}

/* (row, x) katakdagi suv fon rangi: hodisa maydoni > nur > gradient */
static int water_bg(const aquarium_t *aq, int row, int x)
{
    int layer = water_layer(aq, row);
    int halo = halo_at(row, x);

    if (halo >= 0)
        return halo;
    if (use_256 && in_light_ray(aq, row, x))
        return C_RAY0 + layer;
    return C_WATER0 + layer;
}

/* Bitta suv katagi (256 rang): nur qoplamiga qarab bo'sh, ░, ▒ yoki to'liq nur */
static void draw_water_cell(const aquarium_t *aq, int row, int x)
{
    int   layer = water_layer(aq, row);
    float c = ray_coverage(aq, row, x);
    int   y = aq_top + row;
    int   halo = halo_at(row, x);

    if (halo >= 0)
        put_cell(y, x, L' ', C_WATER0, halo, 0);                       /* hodisa maydoni */
    else if (c >= 0.75f)
        put_cell(y, x, L' ', C_WATER0, C_RAY0 + layer, 0);            /* to'liq nur */
    else if (use_unicode && c >= 0.4f)
        put_cell(y, x, L'▒', C_RAY0 + layer, C_WATER0 + layer, 0);    /* yarim */
    else if (use_unicode && c >= 0.12f)
        put_cell(y, x, L'░', C_RAY0 + layer, C_WATER0 + layer, 0);    /* chekka */
    else
        put_cell(y, x, L' ', C_WATER0, water_bg(aq, row, x), 0);
}

/* To'lqin balandligi x nuqtada (taxminan -1.5 .. 1.5). CPU yuklansa (storm -> 1)
 * to'lqinlar tezlashadi va qisqaradi — suv "bo'ronli" ko'rinadi. */
static float wave_value(const aquarium_t *aq, int x)
{
    float t = (float)aq->time * (1.0f + 2.0f * aq->storm);
    float k = 1.0f + 0.6f * aq->storm;

    return sinf(x * 0.35f * k + t * 1.8f) + 0.5f * sinf(x * 0.13f * k - t * 1.1f);
}

/* Suv yuzasidagi to'lqin belgisi. Tinch suvda ko'pik (≈) kam, bo'ronda ko'p. */
static void draw_wave_cell(const aquarium_t *aq, int row, int x)
{
    float v = wave_value(aq, x);
    float foam = 0.8f - 0.9f * aq->storm;               /* ko'pik chegarasi: CPU oshsa pasayadi */
    int   bg = water_bg(aq, row, x);

    if (v > foam)
        put_cell(aq_top + row, x, glyph(L'≈', '~'), C_WAVE1, bg, A_BOLD);
    else if (v > -0.3f)
        put_cell(aq_top + row, x, L'~', C_WAVE2, bg, 0);
    else
        put_cell(aq_top + row, x, glyph(L'˜', '-'), C_WAVE2, bg, 0);
}

/* Butun suvni chizadi: yuzadagi to'lqinlar (CPU), gradient va nurlar */
static void draw_water(const aquarium_t *aq)
{
    int water_rows = aq->height - SAND_ROWS;

    update_rays(aq);
    update_halos(aq);
    for (int x = 0; x < aq->width; x++)
        draw_wave_cell(aq, 0, x);
    for (int row = 1; row < water_rows; row++) {
        for (int x = 0; x < aq->width; x++) {
            /* 8 rangli terminalda nur fon bilan emas, siyrak '/' belgilar bilan */
            if (use_256)
                draw_water_cell(aq, row, x);
            else if (row % 2 == 0 && in_light_ray(aq, row, x))
                put_cell(aq_top + row, x, glyph(L'╱', '/'), C_WAVE2, C_WATER0, A_DIM);
            else
                put_cell(aq_top + row, x, L' ', C_WATER0, water_bg(aq, row, x), 0);
        }
    }
}

/* ---------------------------- Qum va o'tlar ---------------------------- */

/* Kaustika: suv yuzasi yorug'likni sindirib, tubda harakatlanuvchi yorug' dog'lar
 * hosil qiladi. Ikki sinusoida yig'indisi yuqori bo'lgan joylar — jilo. */
static int is_caustic(const aquarium_t *aq, int x)
{
    float t = (float)aq->time;
    float v = sinf(x * 0.9f + t * 1.6f) + sinf(x * 0.37f - t * 0.9f);

    return use_256 && v > 1.35f;
}

/* Qumni chizadi (generatsiya qilingan teksturadan); ustki qatorda kaustika jilolari */
static void draw_sand(const aquarium_t *aq)
{
    if (aq->sand == NULL)
        return;
    for (int r = 0; r < SAND_ROWS; r++) {
        int y  = aq_top + aq->height - SAND_ROWS + r;
        int bg = (r == 0) ? C_SAND_TOP_BG : C_SAND_DEEP_BG;

        for (int x = 0; x < aq->width; x++) {
            int lit = (r == 0 && is_caustic(aq, x));

            switch (aq->sand[r * aq->width + x]) {
            case SAND_LIGHT: put_cell(y, x, glyph(L'░', '.'), lit ? C_CAUSTIC : C_SAND_LIGHT, bg,
                                      lit ? A_BOLD : 0); break;
            case SAND_DARK:  put_cell(y, x, glyph(L'▒', ':'), lit ? C_CAUSTIC : C_SAND_DARK, bg, 0); break;
            case SAND_DOT:   put_cell(y, x, L'.', lit ? C_CAUSTIC : C_SAND_DOT, bg, 0); break;
            case SAND_COLON: put_cell(y, x, L':', lit ? C_CAUSTIC : C_SAND_DOT, bg, 0); break;
            case SAND_ROCK:  put_cell(y, x, glyph(L'◆', 'o'), C_ROCK, bg, A_BOLD); break;
            default:         put_cell(y, x, L'@', C_SHELL, bg, 0); break;
            }
        }
    }
}

/* Suv o'tlari: har bo'g'in sinusoidal tebranadi, har o'tning o'z fazasi */
static void draw_plants(const aquarium_t *aq)
{
    int base = aq->height - SAND_ROWS - 1;    /* qumning ustidagi qator */

    for (int i = 0; i < aq->plant_count; i++) {
        const plant_t *p = &aq->plants[i];

        for (int k = 0; k < p->height; k++) {
            float s = sinf((float)aq->time * 1.3f + p->phase + k * 0.7f);
            int   x = p->x + (int)lroundf(s * 0.8f * (k + 1) / p->height);
            int   row = base - k;
            int   color = ((k + p->tone) % 2 == 0) ? C_PLANT0 : C_PLANT1;

            /* Bo'g'in qaysi tomonga egilgan bo'lsa, shu belgi: ( yoki ); deyarli tik
             * bo'lsa | — uch holat tebranishni silliqroq ko'rsatadi */
            wchar_t ch = (s > 0.3f) ? L')' : (s < -0.3f) ? L'(' : L'|';

            if (x >= 0 && x < aq->width)
                put_cell(aq_top + row, x, ch, color, water_bg(aq, row, x), A_BOLD);
        }
    }
}

/* Pufakchalar: ko'tarilgan sari kattalashadi (. -> o -> O), yuzada yoriladi.
 * O'lcham bosib o'tilgan masofaga bog'liq — suv bosimi kamaygani sari pufak kengayadi. */
static void draw_bubbles(const aquarium_t *aq)
{
    for (int i = 0; i < aq->bubble_count; i++) {
        const bubble_t *b = &aq->bubbles[i];
        int     x = (int)lroundf(b->x + sinf(b->phase) * 0.6f);
        int     row = (int)lroundf(b->y);
        float   risen = b->start_y - b->y;              /* necha qator ko'tarildi */
        wchar_t ch;

        float   sub = b->y - (float)row;                /* katak ichidagi o'rni: -0.5 (tepa) .. 0.5 (past) */

        if (b->pop_timer >= 0.0f)
            ch = L'*';                                  /* yorilish */
        else if (risen < BUBBLE_GROW_ROWS)
            /* Mayda pufak katak ichida ham silliq ko'tariladi: . (past) -> · -> ˙ (tepa) */
            ch = !use_unicode ? L'.' : (sub > 0.17f) ? L'.' : (sub < -0.17f) ? L'˙' : L'·';
        else if (risen < BUBBLE_GROW_ROWS * 2.5f)
            ch = L'o';
        else
            ch = L'O';
        if (x >= 0 && x < aq->width && row >= 0)
            put_cell(aq_top + row, x, ch, b->fault ? C_FAULT_BUBBLE : C_BUBBLE, water_bg(aq, row, x),
                     b->pop_timer >= 0.0f ? A_DIM : 0);
    }
}

/* ---------------------------- Baliqlar ---------------------------- */

/* Yangi jarayon baliqi hozir "yorqin" fazadami (miltillash: oq <-> oila rangi) */
static int new_blink_on(const fish_t *f)
{
    return f->new_timer > 0.0f && (int)(f->new_timer * NEW_BLINK_HZ * 2.0f) % 2 == 0;
}

/* Baliq rangi: holatga (muz, zombi), yangi belgisiga yoki oilaga va qatlamga qarab */
static int fish_color(const fish_t *f)
{
    if (new_blink_on(f))
        return C_NEW_FISH;
    if (f->info.state == PS_ZOMBIE)
        return C_ZOMBIE;
    if (f->info.state == PS_STOPPED)
        return C_ICE;
    return (f->layer == 0 ? C_DIM0 : C_FAM0) + f->family;
}

/* Baliq atributlari: tanlangan — teskari, orqa qatlam va yo'qolayotgan — xira */
static attr_t fish_attr(const fish_t *f, int selected)
{
    attr_t attr = 0;

    if (selected)
        attr |= A_REVERSE;
    if (f->new_timer > 0.0f)
        return attr | A_BOLD;                       /* yangi baliq — orqa qatlamda ham yorqin */
    if (fish_fade(f) > 0.0f || (f->layer == 0 && !use_256))
        attr |= A_DIM;
    if (f->layer == 1 && !use_256)
        attr |= A_BOLD;
    return attr;
}

/* Bitta baliqni chizadi (sprite'ning bo'sh joylari shaffof) */
static void draw_fish(const aquarium_t *aq, const fish_t *f, int selected)
{
    wchar_t row_buf[SPRITE_MAX_W + 1];
    int     x0 = (int)lroundf(f->x), y0 = (int)lroundf(f->y);
    int     color = fish_color(f);
    attr_t  attr = fish_attr(f, selected);
    float   fade = fish_fade(f);

    for (int r = 0; r < fish_height(f); r++) {
        int w = fish_sprite_row(f, r, use_unicode, row_buf);
        int row = y0 + r;

        if (row < 0 || row >= aq->height - SAND_ROWS)
            continue;
        for (int c = 0; c < w; c++) {
            int x = x0 + c;

            if (row_buf[c] == L' ' || x < 0 || x >= aq->width)
                continue;
            /* Yo'qolishning ikkinchi yarmida baliq "eriydi": kataklar asta yo'qoladi */
            if (fade > 0.5f && ((c * 7 + r * 3) % 10) / 10.0f < (fade - 0.5f) * 2.0f)
                continue;
            put_cell(aq_top + row, x, row_buf[c], color, water_bg(aq, row, x), attr);
        }
    }
    /* Muzlagan baliq yonida muz belgisi */
    if (f->info.state == PS_STOPPED && y0 >= 0) {
        int mx = f->dir > 0 ? x0 + fish_width(f) : x0 - 1;

        if (mx >= 0 && mx < aq->width)
            put_cell(aq_top + y0, mx, L'*', C_ICE_MARK, water_bg(aq, y0, mx), A_BOLD);
    }
}

/* Baliqlarni chizish tartibi: orqa qatlam -> oldingi qatlam -> yangilar -> tanlangan eng ustida */
static void draw_all_fish(const aquarium_t *aq)
{
    const fish_t *selected = NULL;

    for (int layer = 0; layer <= 1; layer++) {
        for (int i = 0; i < aq->fish_count; i++) {
            const fish_t *f = &aq->fish[i];

            if (f->info.pid == aq->selected_pid && fish_is_selectable(f)) {
                selected = f;
                continue;
            }
            if (f->layer == layer && f->new_timer <= 0.0f)
                draw_fish(aq, f, 0);
        }
    }
    /* Yangi jarayonlar boshqalar ustida — hech narsa ularni to'sib qo'ymasin */
    for (int i = 0; i < aq->fish_count; i++)
        if (aq->fish[i].new_timer > 0.0f && &aq->fish[i] != selected)
            draw_fish(aq, &aq->fish[i], 0);
    if (selected != NULL)
        draw_fish(aq, selected, 1);
}

/* ---------------------------- Ota-bola chiziqlari ---------------------------- */

/* Tanlangan baliq (yo'q bo'lsa NULL) */
static const fish_t *selected_fish(const aquarium_t *aq)
{
    for (int i = 0; i < aq->fish_count; i++)
        if (aq->fish[i].info.pid == aq->selected_pid && fish_is_selectable(&aq->fish[i]))
            return &aq->fish[i];
    return NULL;
}

/* (x0, y0) dan (x1, y1) gacha nuqtali chiziq: uzunroq o'q bo'ylab har ikkinchi katakka "·" */
static void draw_dotted_line(const aquarium_t *aq, float x0, float y0, float x1, float y1, int color)
{
    float dx = x1 - x0, dy = y1 - y0;
    int   steps = (int)fmaxf(fabsf(dx), fabsf(dy));

    for (int i = 1; i < steps; i += 2) {
        float t = (float)i / (float)steps;
        int   x = (int)lroundf(x0 + dx * t), row = (int)lroundf(y0 + dy * t);

        if (row >= 1 && row < aq->height - SAND_ROWS && x >= 0 && x < aq->width)
            put_cell(aq_top + row, x, glyph(L'·', '.'), color, water_bg(aq, row, x), A_BOLD);
    }
}

/* Tanlangan baliqdan otasiga (sariq) va bolalariga (moviy) chiziq tortadi —
 * jarayonlar daraxtining shu bo'lagi (PPID bog'lanishi) ko'rinadi.
 * Baliqlardan oldin chiziladi, shuning uchun baliqlar chiziq ustida suzadi. */
static void draw_family_links(const aquarium_t *aq)
{
    const fish_t *sel = selected_fish(aq);
    float         sx, sy;

    if (sel == NULL)
        return;
    sx = sel->x + fish_width(sel) / 2.0f;
    sy = sel->y + (fish_height(sel) - 1) / 2.0f;
    for (int i = 0; i < aq->fish_count; i++) {
        const fish_t *g = &aq->fish[i];
        int           color;

        if (g == sel || !fish_is_selectable(g))
            continue;
        if (g->info.pid == sel->info.ppid)
            color = C_LINK_PARENT;                      /* ota */
        else if (g->info.ppid == sel->info.pid)
            color = C_LINK_CHILD;                       /* bola */
        else
            continue;
        draw_dotted_line(aq, sx, sy, g->x + fish_width(g) / 2.0f,
                         g->y + (fish_height(g) - 1) / 2.0f, color);
    }
}

/* ---------------------------- Yorliqlar ---------------------------- */

/* Yorliq joyi bo'shmi (busy — band kataklar xaritasi) */
static int label_fits(const aquarium_t *aq, const char *busy, int row, int x, int len)
{
    for (int i = x - 1; i <= x + len; i++)          /* yonida bitta bo'sh joy qolsin */
        if (i >= 0 && i < aq->width && busy[row * aq->width + i])
            return 0;
    return 1;
}

/* Prioritet belgisi: ⇈ ↑ (yuqori), ↓ ⇊ (past); oddiy prioritetda 0 (belgi yo'q) */
static wchar_t priority_mark(int level)
{
    switch (level) {
    case 2:  return glyph(L'⇈', '^');
    case 1:  return glyph(L'↑', '^');
    case -1: return glyph(L'↓', 'v');
    case -2: return glyph(L'⇊', 'v');
    default: return 0;
    }
}

/* Yorliq oxiridagi prioritet belgisini chizadi (bo'sh joy + strelka) */
static void draw_priority_mark(const aquarium_t *aq, int row, int x, int level)
{
    int color = level > 0 ? C_WARN : C_ICE;          /* yuqori — sariq, past — ko'k */

    put_cell(aq_top + row, x, L' ', C_LABEL, water_bg(aq, row, x), 0);
    put_cell(aq_top + row, x + 1, priority_mark(level), color, water_bg(aq, row, x + 1), A_BOLD);
}

/* Bitta baliq yorlig'ini sig'sa chizadi; qaytaradi: 1 — chizildi.
 * Tanlangan baliqda nom + PID; yangi jarayonda "★ nom" yashil rangda;
 * prioritet oddiy bo'lmasa oxirida strelka (⇈ ↑ ↓ ⇊).
 * Tanlangan, yangi va tugagan baliq yorlig'i ustuvor: to'qnashsa ham chiziladi. */
static int draw_label(const aquarium_t *aq, char *busy, const fish_t *f, int selected)
{
    char text[LABEL_LEN + 16];
    int  is_dead = (f->mode == FISH_DYING);
    int  is_new = !is_dead && f->new_timer > 0.0f;
    int  prefix = (is_new || is_dead) ? 2 : 0;       /* "★ " yoki "× " uchun 2 katak */
    int  suffix = priority_mark(f->info.priority) ? 2 : 0;   /* " ↑" uchun 2 katak */
    int  len, x, row;

    if (selected)
        snprintf(text, sizeof(text), "%.*s %d", LABEL_LEN, f->info.name, f->info.pid);
    else
        snprintf(text, sizeof(text), "%.*s", LABEL_LEN, f->info.name);
    len = (int)strlen(text) + prefix + suffix;
    x = (int)lroundf(f->x) + fish_width(f) / 2 - len / 2;
    if (x < 0) x = 0;
    if (x + len > aq->width) x = aq->width - len;
    row = (int)lroundf(f->y) - 1;                    /* baliq ustida */
    if (row < 1)
        row = (int)lroundf(f->y) + fish_height(f);   /* joy yo'q — ostida */
    if (row < 1 || row >= aq->height - SAND_ROWS)
        return 0;
    if (!selected && !is_new && !is_dead && !label_fits(aq, busy, row, x, len))
        return 0;

    if (suffix) {
        busy[row * aq->width + x + len - 1] = busy[row * aq->width + x + len - 2] = 1;
        draw_priority_mark(aq, row, x + len - 2, f->info.priority);
    }
    for (int i = 0; i < len - suffix; i++) {
        wchar_t mark = is_dead ? glyph(L'×', 'x') : glyph(L'★', '*');
        wchar_t ch = (i >= prefix) ? (wchar_t)(unsigned char)text[i - prefix]
                   : (i == 0) ? mark : L' ';
        int     color = selected ? C_TITLE : (is_new || is_dead) ? C_NEW : C_LABEL;

        busy[row * aq->width + x + i] = 1;
        put_cell(aq_top + row, x + i, ch, color, water_bg(aq, row, x + i),
                 (selected || is_new || is_dead) ? A_BOLD : (f->layer == 0 ? A_DIM : 0));
    }
    return 1;
}

/* Hamma baliq sprite'lari egallagan kataklarni "band" deb belgilaydi —
 * yorliq hech qachon boshqa baliqning ustiga yozilmasin */
static void mark_fish_cells(const aquarium_t *aq, char *busy)
{
    wchar_t row_buf[SPRITE_MAX_W + 1];

    for (int i = 0; i < aq->fish_count; i++) {
        const fish_t *f = &aq->fish[i];
        int x0 = (int)lroundf(f->x), y0 = (int)lroundf(f->y);

        for (int r = 0; r < fish_height(f); r++) {
            int w = fish_sprite_row(f, r, use_unicode, row_buf);

            for (int c = 0; c < w; c++)
                if (row_buf[c] != L' ' && y0 + r >= 0 && y0 + r < aq->height &&
                    x0 + c >= 0 && x0 + c < aq->width)
                    busy[(y0 + r) * aq->width + x0 + c] = 1;
        }
    }
}

/* Yorliqlar: boshqa yorliq yoki baliqqa tegsa — kichikroq baliqniki yashiriladi.
 * Shuning uchun avval tanlangan, keyin kattadan kichikka qarab joylashtiriladi. */
static void draw_labels(const aquarium_t *aq)
{
    static char busy_buf[512 * 256];
    int         cells = aq->width * aq->height;
    int         done[MAX_FISH_LIMIT * 2] = { 0 };
    const fish_t *sel = NULL;

    if (cells > (int)sizeof(busy_buf) || aq->fish_count > MAX_FISH_LIMIT * 2)
        return;
    memset(busy_buf, 0, (size_t)cells);
    mark_fish_cells(aq, busy_buf);
    for (int i = 0; i < aq->fish_count; i++)
        if (aq->fish[i].info.pid == aq->selected_pid && fish_is_selectable(&aq->fish[i]))
            sel = &aq->fish[i];
    if (sel != NULL)
        draw_label(aq, busy_buf, sel, 1);
    /* Yangi va tugagan jarayonlar yorlig'i — tanlangandan keyin, boshqalardan oldin (ustuvor) */
    for (int i = 0; i < aq->fish_count; i++) {
        const fish_t *f = &aq->fish[i];
        int is_new  = f->new_timer > 0.0f && fish_is_selectable(f);
        int is_dead = f->mode == FISH_DYING && !fish_is_gone(f);

        if ((is_new || is_dead) && f != sel) {
            draw_label(aq, busy_buf, f, 0);
            done[i] = 1;
        }
    }

    for (int n = 0; n < aq->fish_count; n++) {
        int best = -1;

        for (int i = 0; i < aq->fish_count; i++)   /* hali chizilmaganlar ichida eng kattasi */
            if (!done[i] && fish_is_selectable(&aq->fish[i]) && &aq->fish[i] != sel &&
                (best < 0 || aq->fish[i].info.rss_kb > aq->fish[best].info.rss_kb))
                best = i;
        if (best < 0)
            break;
        done[best] = 1;
        draw_label(aq, busy_buf, &aq->fish[best], 0);
    }
}

/* ---------------------------- O'lchov chizig'i ---------------------------- */

/* Chap chetdagi chuqurlik shkalasi: baliq chuqurligi RAM'ini bildiradi.
 * Oraliq ekrandagi baliqlarga moslashadi, shuning uchun 1-2-5 qatoridagi
 * belgilardan faqat oraliqqa tushganlari chiziladi (bir-biriga juda yaqinlari tashlanadi).
 * Belgilar fish_depth_fraction bilan joylashadi — baliqlar bilan bir xil formula. */
static void draw_depth_scale(const aquarium_t *aq)
{
    static const struct { unsigned long kb; const char *text; } marks[] = {
        { 1024UL, "1 MB" },      { 2048UL, "2 MB" },      { 5120UL, "5 MB" },
        { 10240UL, "10 MB" },    { 20480UL, "20 MB" },    { 51200UL, "50 MB" },
        { 102400UL, "100 MB" },  { 204800UL, "200 MB" },  { 512000UL, "500 MB" },
        { 1048576UL, "1 GB" },   { 2097152UL, "2 GB" },   { 5242880UL, "5 GB" },
    };
    swim_area_t area;
    int         last_row = -10;

    aquarium_swim_area(aq, &area);
    for (int row = 1; row <= (int)area.bottom; row++)    /* vertikal chiziq */
        put_cell(aq_top + row, 0, glyph(L'│', '|'), C_SCALE, water_bg(aq, row, 0), 0);
    for (size_t i = 0; i < sizeof(marks) / sizeof(marks[0]); i++) {
        float k;
        int   row;

        if (marks[i].kb < area.depth_lo_kb || marks[i].kb > area.depth_hi_kb)
            continue;                                     /* oraliqdan tashqarida */
        k = fish_depth_fraction(marks[i].kb, area.depth_lo_kb, area.depth_hi_kb);
        row = (int)lroundf(area.top + k * (area.bottom - area.top));
        if (row - last_row < 2)
            continue;                                     /* oldingisiga juda yaqin */
        last_row = row;
        put_cell(aq_top + row, 0, glyph(L'├', '+'), C_SCALE, water_bg(aq, row, 0), A_BOLD);
        int c;

        for (c = 0; marks[i].text[c] != '\0'; c++)
            put_cell(aq_top + row, 1 + c, (wchar_t)marks[i].text[c], C_SCALE,
                     water_bg(aq, row, 1 + c), A_BOLD);
        put_cell(aq_top + row, 1 + c, L' ', C_SCALE, water_bg(aq, row, 1 + c), 0);  /* ajratuvchi */
    }
}

/* ---------------------------- Panellar ---------------------------- */

/* Ramka (box drawing) chizadi va ichini panel foni bilan to'ldiradi */
static void draw_box(int y, int x, int h, int w, const char *title)
{
    for (int r = 0; r < h; r++) {
        for (int c = 0; c < w; c++) {
            wchar_t ch = L' ';
            int     fg = C_PANEL_FG;

            if (r == 0 || r == h - 1 || c == 0 || c == w - 1) {
                fg = C_BORDER;
                if ((r == 0 || r == h - 1) && (c == 0 || c == w - 1))
                    ch = use_unicode ? (r == 0 ? (c == 0 ? L'┌' : L'┐') : (c == 0 ? L'└' : L'┘')) : L'+';
                else if (r == 0 || r == h - 1)
                    ch = glyph(L'─', '-');
                else
                    ch = glyph(L'│', '|');
            }
            put_cell(y + r, x + c, ch, fg, C_PANEL_BG, 0);
        }
    }
    if (title != NULL) {
        int n = put_text(y, x + 2, " ", 1, C_TITLE, C_PANEL_BG, A_BOLD);

        n += put_text(y, x + 2 + n, title, w - 6, C_TITLE, C_PANEL_BG, A_BOLD);
        put_text(y, x + 2 + n, " ", 1, C_TITLE, C_PANEL_BG, A_BOLD);
    }
}

/* Status qatori (TZ 4.3): umumiy ko'rsatkichlar ramka ichida */
static void draw_status(const aquarium_t *aq, const view_t *view)
{
    char   text[256];
    double used_gb  = (aq->mem_total_kb - aq->mem_avail_kb) / (1024.0 * 1024.0);
    double total_gb = aq->mem_total_kb / (1024.0 * 1024.0);
    int    n;

    draw_box(0, 0, STATUS_HEIGHT, COLS, "AKVARIUM");
    snprintf(text, sizeof(text),
             "jarayonlar: %d | ko'rsatilmoqda: %d | CPU: %.0f%% | RAM: %.1f/%.1f GB | "
             "saralash: %s | [h] yordam",
             aq->total_count, aq->visible_count, aq->cpu_total, used_gb, total_gb,
             aq->cfg->sort_mode == SORT_BY_CPU ? "CPU" : "RSS");
    n = put_text(1, 2, text, COLS - 4, C_PANEL_FG, C_PANEL_BG, 0);

    /* O'ng tomonda holat belgilari: pauza, filtr, tezlik */
    text[0] = '\0';
    if (aq->cfg->filter[0] != '\0')
        snprintf(text + strlen(text), sizeof(text) - strlen(text), " filtr:%s", aq->cfg->filter);
    if (aq->cfg->only_mine)
        snprintf(text + strlen(text), sizeof(text) - strlen(text), " [meniki]");
    if (view->speed_factor != 1.0f)
        snprintf(text + strlen(text), sizeof(text) - strlen(text), " x%.2g", view->speed_factor);
    if (view->paused)
        snprintf(text + strlen(text), sizeof(text) - strlen(text), " PAUZA");
    if (text[0] != '\0' && 2 + n + (int)strlen(text) < COLS - 2)
        put_text(1, COLS - 2 - (int)strlen(text), text, (int)strlen(text), C_WARN, C_PANEL_BG, A_BOLD);
}

/* Jurnal (pastki panel): oxirgi LOG_LINES hodisa, turi rangli belgi bilan */
static void draw_log(const aquarium_t *aq)
{
    int top = LINES - LOG_HEIGHT;

    draw_box(top, 0, LOG_HEIGHT, COLS, "Hodisalar");
    for (int k = 0; k < LOG_LINES; k++) {
        const event_t *ev = eventlog_get(&aq->log, LOG_LINES - 1 - k);   /* eng yangisi pastda */
        wchar_t        icon;
        int            color;

        if (ev == NULL)
            continue;
        switch (ev->type) {
        case EV_NEW:    icon = L'+';                color = C_GOOD; break;
        case EV_EXIT:   icon = glyph(L'−', '-');    color = C_BAD;  break;
        case EV_SIGNAL: icon = glyph(L'↯', '~');    color = C_WARN; break;
        case EV_SPAWN:  icon = glyph(L'◉', 'o');    color = C_LINK_CHILD; break;
        case EV_PRIORITY: icon = glyph(L'⇅', '^');  color = C_WARN; break;
        default:        icon = L'!';                color = C_BAD;  break;
        }
        put_cell(top + 1 + k, 2, icon, color, C_PANEL_BG, A_BOLD);
        put_text(top + 1 + k, 4, ev->text, COLS - 6, C_PANEL_FG, C_PANEL_BG, 0);
    }
}

/* Progress-bar: ████░░░░ ko'rinishida, fraction 0..1 */
static void draw_bar(int y, int x, int width, double fraction, int color)
{
    int filled = (int)lround(fraction * width);

    if (filled > width) filled = width;
    if (fraction > 0.0 && filled == 0) filled = 1;   /* nol bo'lmasa, kamida bitta katak */
    for (int i = 0; i < width; i++) {
        if (i < filled)
            put_cell(y, x + i, glyph(L'█', '#'), color, C_PANEL_BG, 0);
        else
            put_cell(y, x + i, glyph(L'░', '.'), C_BAR_EMPTY, C_PANEL_BG, 0);
    }
}

/* Xotirani odam o'qiy oladigan formatga keltiradi: 350 MB, 1.2 GB */
static void format_kb(char *out, size_t size, unsigned long kb)
{
    if (kb >= 1024UL * 1024UL)
        snprintf(out, size, "%.1f GB", kb / (1024.0 * 1024.0));
    else if (kb >= 1024UL)
        snprintf(out, size, "%lu MB", kb / 1024UL);
    else
        snprintf(out, size, "%lu KB", kb);
}

/* Holatning o'zbekcha nomi */
static const char *state_name(proc_state_t s)
{
    switch (s) {
    case PS_RUNNING:  return "ishlayapti";
    case PS_SLEEPING: return "uxlayapti";
    case PS_STOPPED:  return "to'xtatilgan";
    case PS_ZOMBIE:   return "zombi";
    default:          return "noma'lum";
    }
}

/* Prioritet darajasining o'zbekcha nomi (PRIO_MIN..PRIO_MAX) */
const char *render_priority_name(int level)
{
    static const char *names[PRIO_MAX - PRIO_MIN + 1] = {
        "eng past", "past", "oddiy", "yuqori", "eng yuqori"
    };

    if (level < PRIO_MIN || level > PRIO_MAX)
        return "?";
    return names[level - PRIO_MIN];
}

/* Ma'lumot panelidagi bitta "kalit: qiymat" qatori */
static void info_line(int y, int x, const char *key, const char *value, int value_color)
{
    put_text(y, x, key, 13, C_MUTED, C_PANEL_BG, 0);
    put_text(y, x + 13, value, INFO_WIDTH - 17, value_color, C_PANEL_BG, A_BOLD);
}

/* O'ngdagi ma'lumot paneli: tanlangan jarayon haqida hamma narsa */
/* Jarayonning bolalari (PPID == pid): hammasi va ekranda baliq bo'lib turganlari */
static void count_children(const aquarium_t *aq, int pid, int *all, int *on_screen)
{
    *all = *on_screen = 0;
    for (int i = 0; i < aq->procs.count; i++)
        if (aq->procs.items[i].ppid == pid && aq->procs.items[i].pid != pid)
            (*all)++;
    for (int i = 0; i < aq->fish_count; i++)
        if (aq->fish[i].info.ppid == pid && aq->fish[i].info.pid != pid &&
            fish_is_selectable(&aq->fish[i]))
            (*on_screen)++;
}

/* Mini-grafik (sparkline): har qiymat bitta katak, 8 balandlik darajasi ▁..█.
 * Eng yangi qiymat o'ngda; tarix hali to'lmagan bo'lsa, chap tomoni bo'sh. */
static void draw_sparkline(int y, int x, const float *v, int n, float lo, float hi, int color)
{
    static const wchar_t bars[] = L"▁▂▃▄▅▆▇█";
    static const char    ascii[] = "_.-=+*#@";

    for (int i = 0; i < HIST_LEN; i++) {
        int     idx = i - (HIST_LEN - n);
        wchar_t ch = L' ';

        if (idx >= 0) {
            float k = hi > lo ? (v[idx] - lo) / (hi - lo) : 0.0f;
            int   level = (int)(k * 7.999f);

            if (level < 0) level = 0;
            if (level > 7) level = 7;
            ch = use_unicode ? bars[level] : (wchar_t)ascii[level];
        }
        put_cell(y, x + i, ch, color, C_PANEL_BG, 0);
    }
}

/* Ma'lumot panelidagi tarix bo'limi: so'nggi HIST_LEN snapshot RAM va CPU grafigi.
 * RAM o'zining min..max oralig'ida (xotira sizishi — o'suvchi zinapoya),
 * CPU esa 0..max (kamida 10%) — kichik tebranish katta ko'rinmasin. */
static void draw_history(int y, int ix, const aquarium_t *aq, const fish_t *f)
{
    float         rss[HIST_LEN], cpu_max = 10.0f, rss_lo, rss_hi;
    char          buf[96], lo_text[32], hi_text[32];
    unsigned long lo = f->rss_hist[0], hi = f->rss_hist[0];

    for (int i = 0; i < f->hist_len; i++) {
        rss[i] = (float)f->rss_hist[i];
        if (f->rss_hist[i] < lo) lo = f->rss_hist[i];
        if (f->rss_hist[i] > hi) hi = f->rss_hist[i];
        if (f->cpu_hist[i] > cpu_max) cpu_max = f->cpu_hist[i];
    }
    /* RAM deyarli o'zgarmasa (1 MB dan kam), grafik o'rtada tekis chiziq */
    rss_lo = (float)lo;
    rss_hi = (hi - lo < 1024) ? rss_lo : (float)hi;
    if (rss_hi == rss_lo) {
        rss_lo -= 1.0f;
        rss_hi += 1.0f;
    }
    snprintf(buf, sizeof(buf), "Tarix: so'nggi %.0f s", f->hist_len * aq->cfg->interval);
    put_text(y, ix, buf, INFO_WIDTH - 4, C_MUTED, C_PANEL_BG, 0);
    put_text(y + 1, ix, "RAM", 4, C_MUTED, C_PANEL_BG, 0);
    draw_sparkline(y + 1, ix + 5, rss, f->hist_len, rss_lo, rss_hi, C_GOOD);
    put_text(y + 2, ix, "CPU", 4, C_MUTED, C_PANEL_BG, 0);
    draw_sparkline(y + 2, ix + 5, f->cpu_hist, f->hist_len, 0.0f, cpu_max, C_WARN);
    format_kb(lo_text, sizeof(lo_text), lo);
    format_kb(hi_text, sizeof(hi_text), hi);
    snprintf(buf, sizeof(buf), "RAM %s..%s  CPU max %.0f%%", lo_text, hi_text, cpu_max);
    put_text(y + 3, ix, buf, INFO_WIDTH - 4, C_MUTED, C_PANEL_BG, 0);
}

static void draw_info(const aquarium_t *aq)
{
    const fish_t      *f = NULL;
    const proc_info_t *head;
    char               buf[96], mem[32];
    int                x = COLS - INFO_WIDTH, y = aq_top, ix = x + 2;
    int                children, on_screen;
    double             ram_frac;

    for (int i = 0; i < aq->fish_count; i++)
        if (aq->fish[i].info.pid == aq->selected_pid && fish_is_selectable(&aq->fish[i]))
            f = &aq->fish[i];
    draw_box(y, x, INFO_HEIGHT, INFO_WIDTH, f ? f->info.name : "Ma'lumot");
    if (f == NULL) {
        put_text(y + 2, ix, "Baliq tanlanmagan.", INFO_WIDTH - 4, C_PANEL_FG, C_PANEL_BG, 0);
        put_text(y + 3, ix, "<- -> yoki Tab bilan tanlang", INFO_WIDTH - 4, C_MUTED, C_PANEL_BG, 0);
        return;
    }
    snprintf(buf, sizeof(buf), "%d", f->info.pid);                 info_line(y + 1, ix, "PID:", buf, C_PANEL_FG);
    snprintf(buf, sizeof(buf), "%d", f->info.ppid);                info_line(y + 2, ix, "PPID:", buf, C_PANEL_FG);
    head = aquarium_find_proc(aq, f->family_pid);
    snprintf(buf, sizeof(buf), "%d (%s)", f->family_pid, head ? head->name : "?");
    info_line(y + 3, ix, "Oila boshi:", buf, C_FAM0 + f->family);
    info_line(y + 4, ix, "Holat:", state_name(f->info.state),
              f->info.state == PS_STOPPED ? C_ICE : f->info.state == PS_ZOMBIE ? C_ZOMBIE : C_GOOD);
    count_children(aq, f->info.pid, &children, &on_screen);
    snprintf(buf, sizeof(buf), "%d ta (ekranda %d)", children, on_screen);
    info_line(y + 5, ix, "Bolalar:", buf, C_LINK_CHILD);

    ram_frac = aq->mem_total_kb ? (double)f->info.rss_kb / aq->mem_total_kb : 0.0;
    format_kb(mem, sizeof(mem), f->info.rss_kb);
    put_text(y + 6, ix, "RAM", 4, C_MUTED, C_PANEL_BG, 0);
    draw_bar(y + 6, ix + 5, 14, ram_frac, C_GOOD);
    snprintf(buf, sizeof(buf), "%s", mem);
    put_text(y + 6, ix + 20, buf, INFO_WIDTH - 24, C_PANEL_FG, C_PANEL_BG, A_BOLD);
    put_text(y + 7, ix, "CPU", 4, C_MUTED, C_PANEL_BG, 0);
    draw_bar(y + 7, ix + 5, 14, f->info.cpu_percent / 100.0, C_WARN);
    snprintf(buf, sizeof(buf), "%.1f%%", f->info.cpu_percent);
    put_text(y + 7, ix + 20, buf, INFO_WIDTH - 24, C_PANEL_FG, C_PANEL_BG, A_BOLD);

    draw_history(y + 8, ix, aq, f);

    snprintf(buf, sizeof(buf), "%d", f->info.threads);            info_line(y + 13, ix, "Thread'lar:", buf, C_PANEL_FG);
    info_line(y + 14, ix, "Egasi:", f->info.is_mine ? "siz" : "boshqa / tizim",
              f->info.is_mine ? C_GOOD : C_WARN);
    info_line(y + 15, ix, "Qatlam:", f->layer ? "oldingi" : "orqa", C_PANEL_FG);
    info_line(y + 16, ix, "Prioritet:", render_priority_name(f->info.priority),
              f->info.priority > 0 ? C_WARN : f->info.priority < 0 ? C_ICE : C_PANEL_FG);
    format_kb(mem, sizeof(mem), f->info.vm_kb);
    info_line(y + 17, ix, "Virtual:", mem, C_PANEL_FG);
    snprintf(buf, sizeof(buf), "%.0f / s", f->info.faults_per_sec);
    info_line(y + 18, ix, "Page fault:", buf,
              f->info.faults_per_sec >= FAULT_BUBBLE_MIN ? C_WARN : C_PANEL_FG);
    put_text(y + INFO_HEIGHT - 3, ix, "[ ] prioritet  [n] ikra", INFO_WIDTH - 4,
             C_MUTED, C_PANEL_BG, 0);
    put_text(y + INFO_HEIGHT - 2, ix, "[k] tugatish [s] muzlat [c] davom", INFO_WIDTH - 4,
             C_MUTED, C_PANEL_BG, 0);
}

/* Yordam oynasi: tugmalar jadvali, markazda; pastida o'lchangan FPS */
static void draw_help(const view_t *view)
{
    char fps_text[48];
    static const char *keys[][2] = {
        { "<- -> / Tab", "baliq tanlash" },        { "sichqoncha", "baliqni bosib tanlash" },
        { "Enter", "ma'lumot paneli" },            { "k", "jarayonni tugatish" },
        { "s / c", "muzlatish / davom ettirish" }, { "n (ikra)", "menyu: demo jarayonlar" },
        { "[ / ]", "prioritet: past / yuqori" },  { "u / K / o", "meniki / kernel / RSS-CPU" },
        { "/", "nom bo'yicha filtr" },             { "+ / -", "animatsiya tezligi" },
        { "p / h / q", "pauza / yordam / chiqish" },
        { "chuqurlik", "RAM (chapda shkala)" }, { "to'lqinlar", "CPU yuklamasi" },
        { "yashil maydon", "yangi jarayon (5 s)" },    { "qizil maydon", "tugagan jarayon" },
        { "sariq pufak", "page fault (xotira sahifasi)" }, { "strelka", "prioritet (yorliq oxirida)" },
    };
    int rows = (int)(sizeof(keys) / sizeof(keys[0]));
    int h = rows + 5, w = 50;
    int y = (LINES - h) / 2, x = (COLS - w) / 2;

    draw_box(y, x, h, w, "Yordam");
    for (int i = 0; i < rows; i++) {
        put_text(y + 2 + i, x + 3, keys[i][0], 14, C_TITLE, C_PANEL_BG, A_BOLD);
        put_text(y + 2 + i, x + 19, keys[i][1], w - 22, C_PANEL_FG, C_PANEL_BG, 0);
    }
    snprintf(fps_text, sizeof(fps_text), "FPS: %.1f   Unicode: %s", view->fps,
             use_unicode ? "ha" : "yo'q");
    put_text(y + h - 2, x + 3, fps_text, w - 6, C_MUTED, C_PANEL_BG, 0);
}

/* Ikra menyusi: markazda ramka, raqamlangan bandlar, tanlangani teskari rangda */
static void draw_menu(const view_t *view)
{
    const char *hint = "Strelka yoki 1-9: tanlash   Enter: ishga tushirish   Esc: yopish";
    char        line[96];
    int         w = (int)strlen(hint) + 6, h = view->menu_count + 6;
    int         y, x;

    for (int i = 0; i < view->menu_count; i++)
        if ((int)strlen(view->menu_items[i]) + 10 > w)
            w = (int)strlen(view->menu_items[i]) + 10;
    if (w > COLS - 2)
        w = COLS - 2;
    y = (LINES - h) / 2;
    x = (COLS - w) / 2;
    draw_box(y, x, h, w, "Ikra: yangi jarayon (fork + exec)");
    for (int i = 0; i < view->menu_count; i++) {
        int selected = (i == view->menu_sel);

        snprintf(line, sizeof(line), " %d  %-*s", i + 1, w - 10, view->menu_items[i]);
        put_text(y + 2 + i, x + 2, line, w - 4, selected ? C_TITLE : C_PANEL_FG, C_PANEL_BG,
                 selected ? (A_REVERSE | A_BOLD) : 0);
    }
    put_text(y + h - 2, x + 3, hint, w - 6, C_MUTED, C_PANEL_BG, 0);
}

/* "Ishlamoqda" oynasi (yuqori o'ng burchak, ma'lumot paneli ochiq bo'lsa uning chap
 * tomonida): har ikra bolasi uchun 3 qator — nomi va taymer, progress chizig'i,
 * hozir nima bo'layotgani so'z bilan. */
static void draw_running(const view_t *view)
{
    int     w = RUN_BOX_WIDTH, h = 2 + 3 * view->run_count;
    int     x = COLS - w - (view->show_info ? INFO_WIDTH : 0), y = aq_top;
    int     bar_w = w - 6;
    wchar_t full = render_unicode() ? L'█' : L'#', empty = render_unicode() ? L'░' : L'.';

    if (x < 0)
        return;                                   /* terminal juda tor — chizmaymiz */
    draw_box(y, x, h, w, "Ishlamoqda");
    for (int i = 0; i < view->run_count; i++) {
        int row = y + 1 + 3 * i;
        int tlen = (int)strlen(view->run_timer[i]);

        put_text(row, x + 3, view->run_title[i], w - 8 - tlen, C_TITLE, C_PANEL_BG, A_BOLD);
        put_text(row, x + w - 3 - tlen, view->run_timer[i], tlen, C_WARN, C_PANEL_BG, A_BOLD);
        if (view->run_progress[i] >= 0.0f) {
            int filled = (int)(view->run_progress[i] * bar_w + 0.5f);

            for (int c = 0; c < bar_w; c++)
                put_cell(row + 1, x + 3 + c, c < filled ? full : empty,
                         c < filled ? C_GOOD : C_BAR_EMPTY, C_PANEL_BG, 0);
        } else {
            put_text(row + 1, x + 3, "vaqti oldindan noma'lum", bar_w, C_MUTED, C_PANEL_BG, 0);
        }
        put_text(row + 2, x + 3, view->run_doing[i], w - 6, C_PANEL_FG, C_PANEL_BG, 0);
    }
}

/* "Natija" oynasi: ikra bolasi tugagach — jurnal ustida, pastki markazda.
 * 1-qator: vaqt va qaytish kodi, 2-qator: demo nimani ko'rsatdi, 3-qator: wait haqida. */
static void draw_result(const view_t *view)
{
    const char *hint = " Esc: yopish ";
    int         h = RESULT_LINES + 2, w = (int)strlen(view->result_title) + 8;
    int         y = LINES - LOG_HEIGHT - h - 1, x;
    int         colors[RESULT_LINES] = { C_PANEL_FG, C_TITLE, C_MUTED };

    for (int i = 0; i < RESULT_LINES; i++)
        if ((int)strlen(view->result_text[i]) + 6 > w)
            w = (int)strlen(view->result_text[i]) + 6;
    if (w > COLS - 4)
        w = COLS - 4;
    x = (COLS - w) / 2;
    draw_box(y, x, h, w, view->result_title);
    for (int i = 0; i < RESULT_LINES; i++)
        put_text(y + 1 + i, x + 3, view->result_text[i], w - 6, colors[i], C_PANEL_BG,
                 i == 0 ? A_BOLD : 0);
    put_text(y + h - 1, x + w - 2 - (int)strlen(hint), hint, (int)strlen(hint),
             C_MUTED, C_PANEL_BG, 0);
}

/* Pastdagi so'rov oynasi (tasdiqlash yoki filtr kiritish) */
static void draw_prompt(const char *prompt)
{
    int w = (int)strlen(prompt) + 6;
    int y = LINES - LOG_HEIGHT - 4, x;

    if (w > COLS - 4)
        w = COLS - 4;
    x = (COLS - w) / 2;
    draw_box(y, x, 3, w, NULL);
    put_text(y + 1, x + 3, prompt, w - 6, C_WARN, C_PANEL_BG, A_BOLD);
}

/* "Terminal juda kichik" ekrani */
static void draw_too_small(void)
{
    const char *msg = "Terminalni kattalashtiring (kamida 80x24)";
    int         len = (int)strlen(msg);

    for (int y = 0; y < LINES; y++)
        for (int x = 0; x < COLS; x++)
            put_cell(y, x, L' ', C_PANEL_FG, C_PANEL_BG, 0);
    put_text(LINES / 2, (COLS - len) / 2 > 0 ? (COLS - len) / 2 : 0, msg, COLS, C_WARN, C_PANEL_BG, A_BOLD);
}

/* ---------------------------- Kadr ---------------------------- */

/* Butun kadrni chizadi (wnoutrefresh/doupdate'ni main.c qiladi) */
void render_frame(const aquarium_t *aq, const view_t *view)
{
    if (!render_screen_ok()) {
        draw_too_small();
        return;
    }
    draw_water(aq);
    draw_sand(aq);
    draw_plants(aq);
    draw_bubbles(aq);
    draw_family_links(aq);
    draw_all_fish(aq);
    draw_labels(aq);
    draw_depth_scale(aq);
    draw_status(aq, view);
    draw_log(aq);
    if (view->run_count > 0)
        draw_running(view);
    if (view->show_info)
        draw_info(aq);
    if (view->show_help)
        draw_help(view);
    if (view->show_result)
        draw_result(view);
    if (view->menu_count > 0)
        draw_menu(view);
    if (view->prompt != NULL)
        draw_prompt(view->prompt);
}

/* ---------------------------- Intro ---------------------------- */

/* "AKVARIUM" harflari, har biri 5 qator ('#' — to'liq katak).
 * Har ustun bitta harf: A, K, V, A, R, I, U, M (C qo'shni satrlarni o'zi birlashtiradi). */
static const char *INTRO_ART[5] = {
    " ### " " " "#   #" " " "#   #" " " " ### " " " "#### " " " "###" " " "#   #" " " "#   #",
    "#   #" " " "#  # " " " "#   #" " " "#   #" " " "#   #" " " " # " " " "#   #" " " "## ##",
    "#####" " " "###  " " " "#   #" " " "#####" " " "#### " " " " # " " " "#   #" " " "# # #",
    "#   #" " " "#  # " " " " # # " " " "#   #" " " "#  # " " " " # " " " "#   #" " " "#   #",
    "#   #" " " "#   #" " " "  #  " " " "#   #" " " "#   #" " " "###" " " " ### " " " "#   #",
};

/* Intro: "AKVARIUM" yozuvi suv ichidan ko'tarilib chiqadi (progress 0..1) */
void render_intro(const aquarium_t *aq, float progress)
{
    int   art_w = (int)strlen(INTRO_ART[1]);
    int   x0 = (aq->width - art_w) / 2;
    float rise = progress < 0.7f ? progress / 0.7f : 1.0f;            /* ko'tarilish */
    float ease = 1.0f - (1.0f - rise) * (1.0f - rise);                /* oxirida sekinlashadi */
    int   target = aq->height / 2 - 4;
    int   y0 = (int)lroundf((float)(aq->height - SAND_ROWS) + (target - (aq->height - SAND_ROWS)) * ease);

    draw_water(aq);
    draw_sand(aq);
    draw_plants(aq);
    draw_bubbles(aq);
    for (int r = 0; r < 5; r++) {
        int row = y0 + r;

        if (row < 1 || row >= aq->height - SAND_ROWS)
            continue;
        for (int c = 0; INTRO_ART[r][c] != '\0'; c++)
            if (INTRO_ART[r][c] == '#' && x0 + c >= 0 && x0 + c < aq->width)
                put_cell(aq_top + row, x0 + c, glyph(L'█', '#'), r < 2 ? C_INTRO0 : C_INTRO1,
                         water_bg(aq, row, x0 + c), A_BOLD);
    }
}

/* ---------------------------- Sichqoncha ---------------------------- */

/* Ekran koordinatasidagi baliq PID'i (yo'q bo'lsa 0); oldingi qatlam ustun */
int render_fish_at(const aquarium_t *aq, int screen_y, int screen_x)
{
    int row = screen_y - aq_top;
    int found = 0;

    for (int layer = 0; layer <= 1; layer++) {
        for (int i = 0; i < aq->fish_count; i++) {
            const fish_t *f = &aq->fish[i];
            int x0 = (int)lroundf(f->x), y0 = (int)lroundf(f->y);

            if (f->layer == layer && fish_is_selectable(f) &&
                row >= y0 && row < y0 + fish_height(f) &&
                screen_x >= x0 && screen_x < x0 + fish_width(f))
                found = f->info.pid;
        }
    }
    return found;
}
