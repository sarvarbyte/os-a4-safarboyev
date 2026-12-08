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
#define FILTER_LEN           32    /* nom filtri uzunligi */
#define MENU_MAX             10    /* ikra menyusidagi qatorlar soni (ko'pi bilan) */
#define EDIT_LEN             100   /* so'rov oynasida qo'lda yoziladigan matn (filtr, buyruq) */
#define RESULT_LINES         3     /* "Natija" oynasidagi matn qatorlari */
#define RESULT_LEN           120   /* bitta qatorning eng katta uzunligi */
#define RESULT_SHOW_SECONDS  12.0  /* "Natija" oynasi shuncha soniyadan keyin o'zi yopiladi */
#define SPAWN_TRACK_MAX      32    /* ikra bolalari jadvali (nomi, izohi, boshlangan vaqti) */
#define RUN_SHOW_MAX         3     /* "Ishlamoqda" oynasida ko'pi bilan shuncha bola */
#define RUN_BOX_WIDTH        64    /* "Ishlamoqda" oynasining kengligi */

/* ---- Animatsiya va vaqt ---- */
#define TARGET_FPS           120   /* kadrlar soni / soniya (standart; 120 Hz ekran uchun) */
#define FPS_MIN              10    /* --fps uchun chegaralar */
#define FPS_MAX              240   /* undan yuqorisini ekran baribir ko'rsatmaydi — CPU behuda ketmasin */
#define MAX_FRAME_DT         0.1f  /* bitta kadrdagi eng katta vaqt qadami (pauzadan keyin sakramaslik uchun) */
#define SPEED_FACTOR_MIN     0.25f /* +/- bilan animatsiya tezligi chegaralari */
#define SPEED_FACTOR_MAX     4.0f
#define INTRO_TIME           1.4f  /* intro davomiyligi, s */

/* ---- Terminal va ekran tuzilmasi ---- */
#define MIN_COLS             80    /* minimal terminal kengligi */
#define MIN_ROWS             24    /* minimal terminal balandligi */
#define STATUS_HEIGHT        3     /* yuqoridagi status ramkasi */
#define LOG_LINES            4     /* jurnalda ko'rinadigan hodisalar */
#define LOG_HEIGHT           (LOG_LINES + 2)
#define INFO_WIDTH           38    /* o'ngdagi ma'lumot paneli kengligi */
#define INFO_HEIGHT          22
#define HIST_LEN             28    /* ma'lumot panelidagi tarix grafigi: so'nggi 28 snapshot */

/* ---- Baliq o'lchami darajalari (RSS chegaralari, KB) ---- */
#define RSS_SMALL_KB         (10UL * 1024)    /* < 10 MB  — mayda */
#define RSS_MEDIUM_KB        (100UL * 1024)   /* < 100 MB — kichik */
#define RSS_WHALE_KB         (500UL * 1024)   /* < 500 MB — o'rta, undan katta — kit */

/* ---- Baliq harakati (katak/soniya) ---- */
#define FISH_SPEED_MIN       1.2f  /* CPU = 0 bo'lsa ham sekin suzadi */
#define FISH_SPEED_MAX       16.0f /* CPU = 100% */
#define BACK_LAYER_SPEED     0.6f  /* orqa qatlam sekinroq (parallaks) */
#define SPEED_LERP_TIME      1.0f  /* yangi tezlikka ~1 s da silliq o'tish */
#define TURN_TIME            0.6f  /* burilish (sekinlash + burilish + tezlanish) */
#define GROW_TIME            0.8f  /* o'lcham o'zgarganda "o'sish" effekti */
#define WANDER_MIN_TIME      4.0f  /* yangi chuqurlik tanlash oralig'i */
#define WANDER_MAX_TIME      10.0f
#define ENTER_SPEED          9.0f  /* kirish animatsiyasi tezligi */
#define ENTER_SPREAD         30.0f /* kirishdan oldin chetdan qancha uzoqda boshlashi mumkin */
#define DYING_RISE_SPEED     3.0f  /* o'lgan baliq yuzaga ko'tarilish tezligi */
#define DYING_FLIP_TIME      0.5f  /* ag'darilishdan oldin to'xtash */
#define FADE_TIME            0.7f  /* yuzada xiralashib yo'qolish */
#define ZOMBIE_SINK_SPEED    0.8f  /* skelet qumga cho'kish tezligi */
#define NEW_MARK_TIME        5.0f  /* yangi jarayon belgisi (yashil maydon, ★, miltillash) vaqti, s */
#define NEW_BLINK_HZ         2.5f  /* yangi baliq miltillash chastotasi */
#define NEW_EXTRA_MAX        15    /* -n limitidan tashqari: yangi jarayonlar (tirik ekan ekranda qoladi) */
#define FAMILY_EXTRA_MAX     20    /* -n limitidan tashqari: tanlangan baliqning otasi va bolalari */
#define SHOAL_RADIUS         4.0f  /* oila to'dasi: yetakchidan shuncha katakdan uzoqlashsa — qaytadi */
#define SHOAL_PER_FISH       0.6f  /* katta oilada to'da kengroq: har baliqqa + shuncha katak */
#define SHOAL_CATCHUP        3.0f  /* to'dadan uzoqda qolgan baliq shuncha barobar tez suzadi */
#define FAMILY_COLORS        6     /* oilalar uchun ranglar soni */
#define MAX_FAMILY_DEPTH     64    /* PPID zanjiri bo'ylab ko'pi bilan qadam (sikldan himoya) */
#define BACK_LAYER_EVERY     3     /* har 3 PID'dan biri orqa qatlamda: pid % 3 == 0 */
#define LABEL_LEN            8     /* baliq ustidagi nom uzunligi */
#define PLACE_ATTEMPTS       12    /* boshlang'ich joy uchun tasodifiy nomzodlar soni */

/* ---- Chuqurlik = RAM (logarifmik shkala), to'lqinlar = CPU ---- */
#define DEPTH_MIN_KB         1024UL                /* boshlang'ich oraliq (snapshot'gacha): 1 MB .. */
#define DEPTH_MAX_KB         (2UL * 1024 * 1024)   /* .. 2 GB; keyin ekrandagi baliqlarga moslashadi */
#define DEPTH_MIN_RATIO      10.0f /* oraliq kamida 10 barobar (bir "o'nlik") — juda tor bo'lmasin */
#define DEPTH_JITTER         1.5f  /* o'z chuqurligi atrofida shuncha qator erkin suzadi */
#define STORM_FULL_CPU       50.0  /* butun tizim CPU shu foizda — eng kuchli to'lqin */
#define STORM_LERP_TIME      1.0f

/* ---- Bezak ---- */
#define WATER_LAYERS         6     /* suv gradienti qatlamlari */
#define SAND_ROWS            2
#define PLANT_MIN            3
#define PLANT_MAX            5
#define PLANT_MAX_HEIGHT     7
#define RAY_COUNT            3     /* yorug'lik nurlari */
#define MAX_BUBBLES          96
#define BUBBLE_SPAWN_TIME    0.30f /* tasodifiy pufakcha oralig'i, s */
#define BUBBLE_TRAIL_TIME    0.18f /* kirayotgan baliq ortidagi iz oralig'i */
#define BUBBLE_GROW_ROWS     3.0f  /* shuncha qator ko'tarilgach pufak kattalashadi */
#define BUBBLE_RISE_SPEED    3.5f
#define BUBBLE_POP_TIME      0.25f
#define FAULT_BUBBLE_MIN     100.0 /* page fault/s shundan ko'p bo'lsa baliq pufak chiqaradi */
#define FAULT_BUBBLE_MAX     4.0f  /* bitta baliqdan ko'pi bilan shuncha pufak / soniya */

/* ---- --list rejimi ---- */
#define LIST_SAMPLE_MS       500   /* CPU% uchun ikki snapshot orasidagi pauza */

/* Saralash rejimi: qaysi baliqlar ekranga chiqadi */
typedef enum {
    SORT_BY_RSS,
    SORT_BY_CPU
} sort_mode_t;

/* Dastur sozlamalari — main.c argumentlardan to'ldiradi, ui.c ish paytida o'zgartiradi */
typedef struct {
    double      interval;     /* -i: snapshot oralig'i, soniya */
    int         max_fish;     /* -n: ekrandagi baliqlar chegarasi */
    int         fps;          /* --fps: kadrlar soni / soniya */
    int         only_mine;    /* -u / 'u': faqat o'z jarayonlarim */
    int         list_mode;    /* --list: akvariumsiz jadval rejimi */
    int         no_intro;     /* --no-intro: introni o'tkazib yuborish */
    int         force_ascii;  /* --ascii: Unicode o'rniga ASCII sprite'lar */
    int         show_kernel;  /* 'K': kernel thread'larni ko'rsatish */
    sort_mode_t sort_mode;    /* 'o': RSS yoki CPU bo'yicha saralash */
    char        filter[FILTER_LEN];  /* '/': nom bo'yicha filtr (bo'sh = yo'q) */
} config_t;

#endif /* CONFIG_H */
