/*
 * eventlog.c — hodisalar jurnali uchun halqa bufer (ring buffer).
 * Bufer to'lganda eng eski hodisa ustidan yoziladi, shuning uchun
 * xotira hech qachon o'smaydi va malloc kerak emas.
 */
#include "eventlog.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Jurnalni bo'sh holatga keltiradi */
void eventlog_init(eventlog_t *log)
{
    memset(log, 0, sizeof(*log));
}

/* Yangi hodisa qo'shadi; matn printf formatida beriladi */
void eventlog_add(eventlog_t *log, event_type_t type, const char *fmt, ...)
{
    event_t *ev = &log->items[log->head];
    va_list args;

    ev->type = type;
    va_start(args, fmt);
    vsnprintf(ev->text, sizeof(ev->text), fmt, args);
    va_end(args);

    /* head oxiriga yetsa boshiga qaytadi — shuning uchun "halqa" */
    log->head = (log->head + 1) % EVENTLOG_CAPACITY;
    if (log->count < EVENTLOG_CAPACITY)
        log->count++;
}

/* age = 0 — eng yangi hodisa, 1 — undan oldingisi va h.k.
 * Bunday hodisa bo'lmasa NULL qaytaradi. */
const event_t *eventlog_get(const eventlog_t *log, int age)
{
    int index;

    if (age < 0 || age >= log->count)
        return NULL;
    index = (log->head - 1 - age + EVENTLOG_CAPACITY) % EVENTLOG_CAPACITY;
    return &log->items[index];
}
