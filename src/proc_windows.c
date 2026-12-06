/*
 * proc_windows.c — proc.h interfeysining Windows amalga oshirilishi.
 * Ma'lumot Windows API'dan olinadi (ToolHelp32, GetProcessMemoryInfo, GetProcessTimes).
 * 1-bosqich: skelet. Snapshot va signallar 2-bosqichda yoziladi.
 */
#include "proc.h"

#include <stdlib.h>
#include <windows.h>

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

/* Hamma jarayonlarni o'qiydi; 0 = OK (2-bosqichda yoziladi) */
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

/* Jarayonni tugatadi (TerminateProcess) — 2-bosqichda */
int proc_kill(int pid)
{
    (void)pid;
    last_error = "proc_kill hali yozilmagan (2-bosqich)";
    return -1;
}

/* Jarayonni muzlatadi (SuspendThread) — 2-bosqichda */
int proc_suspend(int pid)
{
    (void)pid;
    last_error = "proc_suspend hali yozilmagan (2-bosqich)";
    return -1;
}

/* Muzlatilgan jarayonni davom ettiradi (ResumeThread) — 2-bosqichda */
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

/* Joriy jarayonning PID'i (Windows'da PID = "process identifier") */
int proc_self_pid(void)
{
    return (int)GetCurrentProcessId();
}

/* Mantiqiy protsessorlar soni */
int proc_cpu_count(void)
{
    SYSTEM_INFO info;

    GetSystemInfo(&info);
    return info.dwNumberOfProcessors > 0 ? (int)info.dwNumberOfProcessors : 1;
}
