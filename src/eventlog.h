/*
 * eventlog.h — hodisalar jurnali (pastki panel).
 * Oxirgi EVENTLOG_CAPACITY ta hodisa halqa buferda (ring buffer) saqlanadi.
 */
#ifndef EVENTLOG_H
#define EVENTLOG_H

#define EVENTLOG_CAPACITY  32   /* buferdagi eng ko'p hodisalar soni */
#define EVENTLOG_TEXT_LEN  96   /* bitta hodisa matnining uzunligi */

/* Hodisa turi — jurnalda rangli belgi bilan ko'rsatiladi */
typedef enum {
    EV_NEW,      /* yangi jarayon  — yashil '+' */
    EV_EXIT,     /* jarayon tugadi — qizil '-' */
    EV_SIGNAL,   /* signal yuborildi — sariq belgi */
    EV_SPAWN,    /* ikra: akvarium o'zi jarayon yaratdi — moviy belgi */
    EV_PRIORITY, /* prioritet o'zgartirildi — sariq strelka */
    EV_ERROR     /* xato — qizil '!' */
} event_type_t;

typedef struct {
    event_type_t type;
    char         text[EVENTLOG_TEXT_LEN];
} event_t;

/* Halqa bufer: yangi hodisa eng eskisining o'rniga yoziladi */
typedef struct {
    event_t items[EVENTLOG_CAPACITY];
    int     head;    /* keyingi yoziladigan joy */
    int     count;   /* hozir nechta hodisa bor */
} eventlog_t;

void eventlog_init(eventlog_t *log);
void eventlog_add(eventlog_t *log, event_type_t type, const char *fmt, ...);
const event_t *eventlog_get(const eventlog_t *log, int age);

#endif /* EVENTLOG_H */
