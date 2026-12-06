/*
 * fish.h — bitta baliq: sprite tanlash, holat va harakat.
 * Har bir baliq bitta jarayonga (PID + nom) mos keladi.
 * To'liq tuzilma 3-4-bosqichlarda kengaytiriladi.
 */
#ifndef FISH_H
#define FISH_H

#include "proc.h"

/* Baliq o'lchami darajasi — RSS bo'yicha (TZ 4.2) */
typedef enum {
    FISH_TINY,    /* < 10 MB    */
    FISH_SMALL,   /* 10–100 MB  */
    FISH_MEDIUM,  /* 100–500 MB */
    FISH_WHALE    /* >= 500 MB  */
} fish_size_t;

fish_size_t fish_size_from_rss(unsigned long rss_kb);

#endif /* FISH_H */
