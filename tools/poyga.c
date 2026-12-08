/*
 * poyga.c — demo: rejalashtiruvchi (scheduler) va prioritet. N ta bola jarayon
 * BITTA protsessor yadrosiga bog'lanadi (CPU affinity) va to'xtovsiz hisoblaydi —
 * ular shu yadro uchun "poyga" qiladi. Prioritetlar teng bo'lsa, rejalashtiruvchi
 * CPU vaqtini teng bo'ladi (har biri ~100/N %). Akvariumda bittasini tanlab `]`
 * (prioritetni oshirish) yoki `[` (pasaytirish) bosilsa, uning CPU ulushi va
 * baliq tezligi darhol o'zgaradi.
 *   Linux:   sched_setaffinity() + fork(); prioritet — nice (setpriority).
 *   Windows: SetProcessAffinityMask() + CreateProcess(); prioritet — SetPriorityClass.
 * Bolalar ota jarayonning affinity'sini meros qilib oladi.
 * Foydalanish: poyga [N]      (N = 2..8, standart 3)
 */
#ifndef _WIN32
#define _GNU_SOURCE              /* sched_setaffinity va CPU_SET uchun (Linux) */
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sched.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#endif

#define MIN_RACERS     2
#define MAX_RACERS     8
#define RACE_SECONDS   120   /* poyga davomiyligi — keyin bolalar o'zi tugaydi */
#define BASE_MB        10    /* har bola xotirasi: 10, 20, 40 ... MB — baliqlar */
                             /* har xil chuqurlikda, alohida "yo'lak"da suzadi */

/* volatile — -O2 bo'sh siklni va ishlatilmaydigan xotirani olib tashlamasin */
static char *volatile          kept_memory;
static volatile unsigned long  spin_counter;

/* Joriy vaqt, soniya (monoton soat) */
static double now_seconds(void)
{
#ifdef _WIN32
    return (double)GetTickCount64() / 1000.0;
#else
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
#endif
}

/* Bola: mb megabayt xotira oladi va RACE_SECONDS davomida to'xtovsiz hisoblaydi.
 * U hech qachon uxlamaydi — qancha CPU olishini faqat rejalashtiruvchi hal qiladi. */
static int racer_work(int mb)
{
    size_t size = (size_t)mb * 1024 * 1024;
    char  *memory = malloc(size);
    double end = now_seconds() + RACE_SECONDS;

    if (memory == NULL) {
        fprintf(stderr, "bola: %d MB xotira ajratilmadi\n", mb);
        return 1;
    }
    memset(memory, 1, size);                 /* sahifalar fizik xotiraga tushsin (RSS) */
    kept_memory = memory;
    while (now_seconds() < end)
        for (int i = 0; i < 100000; i++)     /* soatni har safar so'ramaslik uchun ichki sikl */
            spin_counter++;
    free(memory);
    return 0;
}

/* Bolaning xotirasi: 10, 20, 40, 80 ... MB (100 MB dan oshmaydi) */
static int racer_mb(int index)
{
    int mb = BASE_MB << index;

    return mb > 100 ? 100 : mb;
}

#ifdef _WIN32
/* Windows: joriy jarayonni 0-yadroga bog'laydi; CreateProcess bolalari buni meros oladi */
static int pin_to_first_cpu(void)
{
    return SetProcessAffinityMask(GetCurrentProcess(), 1) ? 0 : -1;
}

/* Windows: o'zini "--child MB" bilan bola sifatida ishga tushiradi */
static HANDLE spawn_racer(int mb)
{
    char                self[MAX_PATH];
    char                cmd[MAX_PATH + 32];
    STARTUPINFOA        si;
    PROCESS_INFORMATION pi;

    GetModuleFileNameA(NULL, self, sizeof(self));
    snprintf(cmd, sizeof(cmd), "\"%s\" --child %d", self, mb);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        fprintf(stderr, "CreateProcess xatosi: %lu\n", (unsigned long)GetLastError());
        return NULL;
    }
    CloseHandle(pi.hThread);
    printf("  poygachi PID %lu: %d MB\n", (unsigned long)pi.dwProcessId, mb);
    return pi.hProcess;
}

/* Windows: N ta poygachi yaratib, hammasi tugashini kutadi */
static int run_parent(int n)
{
    HANDLE racers[MAX_RACERS];
    int    count = 0;

    for (int i = 0; i < n; i++) {
        HANDLE h = spawn_racer(racer_mb(i));

        if (h != NULL)
            racers[count++] = h;
    }
    WaitForMultipleObjects((DWORD)count, racers, TRUE, INFINITE);
    for (int i = 0; i < count; i++)
        CloseHandle(racers[i]);
    return 0;
}
#else
/* Linux: joriy jarayonni 0-yadroga bog'laydi; fork() bolalari buni meros oladi */
static int pin_to_first_cpu(void)
{
    cpu_set_t set;

    CPU_ZERO(&set);
    CPU_SET(0, &set);
    return sched_setaffinity(0, sizeof(set), &set);
}

/* Linux: fork() bilan N ta poygachi yaratadi va hammasini waitpid() bilan kutadi */
static int run_parent(int n)
{
    for (int i = 0; i < n; i++) {
        pid_t pid = fork();

        if (pid < 0) {
            perror("fork");
            break;
        }
        if (pid == 0)                            /* bola */
            exit(racer_work(racer_mb(i)));
        printf("  poygachi PID %d: %d MB\n", (int)pid, racer_mb(i));
    }
    while (waitpid(-1, NULL, 0) > 0)             /* hamma bolalarni kutamiz (zombi qolmasin) */
        ;
    return 0;
}
#endif

int main(int argc, char **argv)
{
    int n = 3;

    /* Windows bola rejimi: poyga --child MB */
    if (argc == 3 && strcmp(argv[1], "--child") == 0)
        return racer_work(atoi(argv[2]));

    if (argc > 1)
        n = atoi(argv[1]);
    if (n < MIN_RACERS || n > MAX_RACERS) {
        fprintf(stderr, "Foydalanish: %s [N]   (N = %d..%d)\n", argv[0], MIN_RACERS, MAX_RACERS);
        return 2;
    }
    if (pin_to_first_cpu() != 0)
        fprintf(stderr, "Ogohlantirish: 0-yadroga bog'lab bo'lmadi, poyga adolatsiz bo'lishi mumkin\n");
    printf("poyga: %d ta jarayon bitta yadro (CPU 0) uchun %d s poyga qiladi\n", n, RACE_SECONDS);
    printf("Akvariumda poygachini tanlang va ] / [ bilan prioritetini o'zgartiring.\n");
    run_parent(n);
    printf("poyga: tugadi\n");
    return 0;
}
