/*
 * snapshot.h — jarayonlar "surati"ni alohida oqimda (pthread) olish.
 * Snapshot oqimi /proc (yoki Windows API) dan o'qiydi, animatsiya oqimi esa
 * tayyor natijani mutex ostida bir zumda olib ketadi — hech qachon diskni kutmaydi.
 */
#ifndef SNAPSHOT_H
#define SNAPSHOT_H

#include "proc.h"

/* Bitta snapshot: jarayonlar ro'yxati + tizim xotirasi */
typedef struct {
    proc_list_t   list;
    unsigned long mem_total_kb;
    unsigned long mem_avail_kb;
} snapshot_t;

int  snapshot_take(snapshot_t *out);
void snapshot_free(snapshot_t *snap);

int  sampler_start(double interval);
void sampler_stop(void);
int  sampler_poll(snapshot_t *out);
void sampler_set_paused(int paused);
void sampler_request_now(void);

#endif /* SNAPSHOT_H */
