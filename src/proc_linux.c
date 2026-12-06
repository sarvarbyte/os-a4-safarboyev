/*
 * proc_linux.c — proc.h interfeysining Linux amalga oshirilishi.
 * Ma'lumot /proc virtual fayl tizimidan o'qiladi, signallar kill() bilan yuboriladi.
 * 1-bosqich: skelet. Snapshot va signallar 2-bosqichda yoziladi.
 */
#include "proc.h"

#include <stdlib.h>
#include <unistd.h>

/* Oxirgi xato matni — proc_last_error() qaytaradi */
static const char *last_error = "";

/* Platforma qatlamini tayyorlaydi; 0 = OK */
int proc_init(void)
{
    return 0;
}

/* Platforma qatlami ajratgan resurslarni bo'shatadi */
void proc_shutdown(void)
{
}

/* Hamma jarayonlarni /proc dan o'qiydi; 0 = OK (2-bosqichda yoziladi) */
int proc_snapshot(proc_list_t *out)
{
    out->items = NULL;
    out->count = 0;
    out->capacity = 0;
    last_error = "proc_snapshot hali yozilmagan (2-bosqich)";
    return -1;
}

/* Ro'yxat xotirasini bo'shatadi */
void proc_list_free(proc_list_t *list)
{
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

/* SIGTERM yuboradi — 2-bosqichda */
int proc_kill(int pid)
{
    (void)pid;
    last_error = "proc_kill hali yozilmagan (2-bosqich)";
    return -1;
}

/* SIGSTOP yuboradi — 2-bosqichda */
int proc_suspend(int pid)
{
    (void)pid;
    last_error = "proc_suspend hali yozilmagan (2-bosqich)";
    return -1;
}

/* SIGCONT yuboradi — 2-bosqichda */
int proc_resume(int pid)
{
    (void)pid;
    last_error = "proc_resume hali yozilmagan (2-bosqich)";
    return -1;
}

/* Oxirgi xato matnini qaytaradi */
const char *proc_last_error(void)
{
    return last_error;
}

/* Joriy jarayonning PID'i — getpid() tizim chaqiruvi */
int proc_self_pid(void)
{
    return (int)getpid();
}

/* Onlayn protsessorlar soni */
int proc_cpu_count(void)
{
    long n = sysconf(_SC_NPROCESSORS_ONLN);

    return n > 0 ? (int)n : 1;
}
