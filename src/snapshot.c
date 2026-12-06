/*
 * snapshot.c — jarayonlar snapshot'ini alohida pthread oqimida olish.
 * OS tushunchasi: thread'lar va sinxronizatsiya. Snapshot oqimi sekin ish
 * (/proc dan yuzlab fayl o'qish) bilan band bo'lganda ham animatsiya oqimi
 * to'xtamaydi. Ma'lumot "ikki bufer" orqali almashiladi:
 *   1) snapshot oqimi yangi ro'yxatni O'Z buferida, mutex'siz tayyorlaydi;
 *   2) mutex ostida uni "tayyor" buferga qo'yadi (faqat ko'rsatkich almashadi);
 *   3) animatsiya oqimi mutex ostida tayyor buferni olib ketadi.
 * Mutex ikkala oqim bir vaqtda bitta buferga tegmasligini kafolatlaydi (race condition yo'q).
 */
#include "snapshot.h"

#include <pthread.h>
#include <string.h>

#define SAMPLER_TICK 0.05   /* oqim to'xtash/pauza buyrug'ini shuncha soniyada tekshiradi */

/* Oqimlar o'rtasidagi umumiy holat — hamma maydonlar `lock` ostida */
static struct {
    pthread_mutex_t lock;
    pthread_t       thread;
    snapshot_t      ready;        /* tayyor, hali olinmagan snapshot */
    int             has_ready;
    int             running;      /* 0 — oqim to'xtashi kerak */
    int             paused;
    int             want_now;     /* darhol yangi snapshot so'raldi */
    double          interval;
    int             started;
} shared = { .lock = PTHREAD_MUTEX_INITIALIZER };

/* Bitta snapshot oladi: jarayonlar ro'yxati + tizim xotirasi; 0 = OK */
int snapshot_take(snapshot_t *out)
{
    memset(out, 0, sizeof(*out));
    if (proc_snapshot(&out->list) != 0)
        return -1;
    if (proc_memory_info(&out->mem_total_kb, &out->mem_avail_kb) != 0) {
        out->mem_total_kb = 0;
        out->mem_avail_kb = 0;
    }
    return 0;
}

/* Snapshot xotirasini bo'shatadi */
void snapshot_free(snapshot_t *snap)
{
    proc_list_free(&snap->list);
}

/* Navbatdagi snapshot vaqti keldimi (yoki to'xtash so'raldimi) — kutadi.
 * Qaytaradi: 1 — davom etish, 0 — oqim to'xtashi kerak. */
static int wait_next_round(void)
{
    double waited = 0.0;

    for (;;) {
        int running, paused, want_now;
        double interval;

        pthread_mutex_lock(&shared.lock);
        running  = shared.running;
        paused   = shared.paused;
        want_now = shared.want_now;
        interval = shared.interval;
        shared.want_now = 0;
        pthread_mutex_unlock(&shared.lock);

        if (!running)
            return 0;
        if (want_now || (!paused && waited >= interval))
            return 1;
        proc_sleep(SAMPLER_TICK);
        waited += SAMPLER_TICK;
    }
}

/* Snapshot oqimining asosiy funksiyasi */
static void *sampler_main(void *arg)
{
    (void)arg;
    do {
        snapshot_t fresh;

        if (snapshot_take(&fresh) != 0)
            continue;                         /* o'qib bo'lmadi — keyingi safar */
        pthread_mutex_lock(&shared.lock);
        if (shared.has_ready)
            snapshot_free(&shared.ready);     /* olinmagan eski natija — eskirdi */
        shared.ready = fresh;                 /* faqat struct ko'chiriladi, ro'yxat emas */
        shared.has_ready = 1;
        pthread_mutex_unlock(&shared.lock);
    } while (wait_next_round());
    return NULL;
}

/* Snapshot oqimini ishga tushiradi; 0 = OK */
int sampler_start(double interval)
{
    shared.interval  = interval;
    shared.running   = 1;
    shared.paused    = 0;
    shared.has_ready = 0;
    if (pthread_create(&shared.thread, NULL, sampler_main, NULL) != 0)
        return -1;
    shared.started = 1;
    return 0;
}

/* Oqimni to'xtatadi va tugashini kutadi (pthread_join), qolgan xotirani bo'shatadi */
void sampler_stop(void)
{
    if (!shared.started)
        return;
    pthread_mutex_lock(&shared.lock);
    shared.running = 0;
    pthread_mutex_unlock(&shared.lock);
    pthread_join(shared.thread, NULL);
    if (shared.has_ready)
        snapshot_free(&shared.ready);
    shared.has_ready = 0;
    shared.started = 0;
}

/* Animatsiya oqimi chaqiradi: yangi snapshot bo'lsa uni out ga olib beradi.
 * Hech qachon kutmaydi — mutex faqat bir necha ko'rsatma vaqtida band.
 * Qaytaradi: 1 — yangi snapshot olindi, 0 — hali yo'q. */
int sampler_poll(snapshot_t *out)
{
    int got = 0;

    pthread_mutex_lock(&shared.lock);
    if (shared.has_ready) {
        *out = shared.ready;                  /* egalik animatsiya oqimiga o'tdi */
        shared.has_ready = 0;
        got = 1;
    }
    pthread_mutex_unlock(&shared.lock);
    return got;
}

/* Pauza: snapshot olish to'xtatiladi (p tugmasi) */
void sampler_set_paused(int paused)
{
    pthread_mutex_lock(&shared.lock);
    shared.paused = paused;
    pthread_mutex_unlock(&shared.lock);
}

/* Darhol yangi snapshot so'raydi (masalan filtr o'zgarganda yoki signaldan keyin) */
void sampler_request_now(void)
{
    pthread_mutex_lock(&shared.lock);
    shared.want_now = 1;
    pthread_mutex_unlock(&shared.lock);
}
