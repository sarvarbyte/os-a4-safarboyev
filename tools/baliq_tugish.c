/*
 * baliq_tugish.c — demo: N ta bola jarayon yaratadi; har biri turli hajmda xotira
 * va turli darajada CPU ishlatadi, keyin birin-ketin tugaydi. Akvariumda bitta
 * rangli baliqlar oilasi paydo bo'lib, keyin birma-bir yuzaga qalqib chiqadi.
 *   Linux:   fork()  — ota jarayonning nusxasi yaratiladi, keyin waitpid() bilan kutiladi.
 *   Windows: CreateProcess() — fork yo'q, shuning uchun dastur o'zini "--child" argumenti
 *            bilan qayta ishga tushiradi, keyin WaitForMultipleObjects() bilan kutadi.
 * Har bola har 0.5 s da 4 MB yangi xotira olib, unga yozadi va qaytaradi (demand paging):
 * har yozuvda sahifa yo'q — page fault. Akvariumda baliqlardan sariq pufakchalar chiqadi.
 * Foydalanish: baliq_tugish [N]      (N = 1..20, standart 5)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#endif

#define MAX_CHILDREN   20
#define BASE_LIFETIME  30    /* birinchi bola 30 s yashaydi */
#define LIFETIME_STEP  4     /* har keyingisi 4 s ko'proq — birma-bir tugaydi */
#define SLICE_MS       100   /* CPU yuklamasi shu bo'laklarda: band + uxlash */
#define CHURN_MB       4     /* page fault demosi: har safar shuncha yangi xotira */
#define CHURN_EVERY_MS 500   /* ... har shuncha millisekundda */

/* Bolalar uchun xotira (MB) va CPU (%) — har xil o'lchamdagi baliqlar chiqishi uchun */
static const int CHILD_MB[]  = { 5, 50, 200, 20, 120, 8, 300 };
static const int CHILD_CPU[] = { 0, 10, 30, 5, 60, 20, 90 };
#define PROFILE_COUNT ((int)(sizeof(CHILD_MB) / sizeof(CHILD_MB[0])))

/* ---------------- Platformaga bog'liq kichik yordamchilar ---------------- */

/* Joriy vaqt, millisekund (monoton soat) */
static long long now_ms(void)
{
#ifdef _WIN32
    return (long long)GetTickCount64();
#else
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

/* Oqimni ms millisekund uxlatadi */
static void sleep_ms(int ms)
{
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts = { ms / 1000, (long)(ms % 1000) * 1000000L };

    nanosleep(&ts, NULL);
#endif
}

/* Page fault demosi: OS'dan to'g'ridan-to'g'ri yangi sahifalar oladi, ularga yozadi va
 * qaytaradi. Yangi sahifa birinchi yozilganda fizik xotirada yo'q — page fault, kernel
 * nol bilan to'ldirilgan sahifani beradi (demand paging). malloc emas: u xotirani
 * qayta ishlatib, page fault bermasligi mumkin. */
static void churn_pages(void)
{
    size_t size = (size_t)CHURN_MB * 1024 * 1024;
#ifdef _WIN32
    char *pages = VirtualAlloc(NULL, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);

    if (pages == NULL)
        return;
    memset(pages, 1, size);
    VirtualFree(pages, 0, MEM_RELEASE);
#else
    char *pages = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

    if (pages == MAP_FAILED)
        return;
    memset(pages, 1, size);
    munmap(pages, size);
#endif
}

/* ---------------- Bola jarayon ishi (ikkala platformada bir xil) ---------------- */

/* volatile — kompilyator "bu xotira ishlatilmaydi" deb malloc/memset'ni olib
 * tashlamasligi (-O2 optimizatsiyasi) va bo'sh siklni o'chirmasligi uchun */
static char *volatile          kept_memory;
static volatile unsigned long  spin_counter;

/* Bola: mb megabayt xotira oladi va seconds soniya davomida cpu% yuklaydi */
static int child_work(int mb, int cpu, int seconds)
{
    size_t    size = (size_t)mb * 1024 * 1024;
    char     *memory = malloc(size > 0 ? size : 1);
    long long end = now_ms() + (long long)seconds * 1000;
    long long next_churn = now_ms();

    if (memory == NULL) {
        fprintf(stderr, "bola: %d MB xotira ajratilmadi\n", mb);
        return 1;
    }
    /* memset — sahifalarga haqiqatan yozamiz, shunda ular fizik xotiraga tushadi (RSS o'sadi) */
    memset(memory, 1, size);
    kept_memory = memory;

    while (now_ms() < end) {
        long long busy_until = now_ms() + SLICE_MS * cpu / 100;

        if (now_ms() >= next_churn) {                /* page fault'lar (sariq pufakchalar) */
            churn_pages();
            next_churn += CHURN_EVERY_MS;
        }
        while (now_ms() < busy_until)
            spin_counter++;                          /* band ishlash — CPU yuklamasi */
        sleep_ms(SLICE_MS * (100 - cpu) / 100);      /* qolgan vaqt — dam olish */
    }
    free(memory);
    return 0;
}

/* ---------------- Ota jarayon ---------------- */

#ifdef _WIN32
/* Windows: o'zini "--child MB CPU SONIYA" bilan bola sifatida ishga tushiradi */
static HANDLE spawn_child(int mb, int cpu, int seconds)
{
    char                self[MAX_PATH];
    char                cmd[MAX_PATH + 64];
    STARTUPINFOA        si;
    PROCESS_INFORMATION pi;

    GetModuleFileNameA(NULL, self, sizeof(self));
    snprintf(cmd, sizeof(cmd), "\"%s\" --child %d %d %d", self, mb, cpu, seconds);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (!CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        fprintf(stderr, "CreateProcess xatosi: %lu\n", (unsigned long)GetLastError());
        return NULL;
    }
    CloseHandle(pi.hThread);                         /* bizga faqat jarayon handle'i kerak */
    printf("  bola PID %lu: %d MB, CPU %d%%, %d s\n", (unsigned long)pi.dwProcessId, mb, cpu, seconds);
    return pi.hProcess;
}

/* Windows: N ta bola yaratib, hammasi tugashini kutadi */
static int run_parent(int n)
{
    HANDLE children[MAX_CHILDREN];
    int    count = 0;

    for (int i = 0; i < n; i++) {
        HANDLE h = spawn_child(CHILD_MB[i % PROFILE_COUNT], CHILD_CPU[i % PROFILE_COUNT],
                               BASE_LIFETIME + i * LIFETIME_STEP);
        if (h != NULL)
            children[count++] = h;
    }
    /* Hamma bolalar tugashini kutish (Linux'dagi waitpid o'rniga) */
    WaitForMultipleObjects((DWORD)count, children, TRUE, INFINITE);
    for (int i = 0; i < count; i++)
        CloseHandle(children[i]);
    return 0;
}
#else
/* Linux: fork() bilan N ta bola yaratadi va har birini waitpid() bilan kutadi */
static int run_parent(int n)
{
    for (int i = 0; i < n; i++) {
        int   mb = CHILD_MB[i % PROFILE_COUNT], cpu = CHILD_CPU[i % PROFILE_COUNT];
        int   seconds = BASE_LIFETIME + i * LIFETIME_STEP;
        pid_t pid = fork();                          /* shu yerda jarayon ikkiga bo'linadi */

        if (pid < 0) {
            perror("fork");
            break;
        }
        if (pid == 0)                                /* bola: fork() 0 qaytaradi */
            exit(child_work(mb, cpu, seconds));
        printf("  bola PID %d: %d MB, CPU %d%%, %d s\n", (int)pid, mb, cpu, seconds);
    }
    /* Ota har bir bolani kutadi — aks holda tugagan bolalar zombi bo'lib qolardi */
    for (;;) {
        int   status;
        pid_t done = waitpid(-1, &status, 0);

        if (done <= 0)
            break;                                   /* boshqa bola qolmadi */
        printf("  bola PID %d tugadi\n", (int)done);
    }
    return 0;
}
#endif

int main(int argc, char **argv)
{
    int n = 5;

    /* Windows bola rejimi: baliq_tugish --child MB CPU SONIYA */
    if (argc == 5 && strcmp(argv[1], "--child") == 0)
        return child_work(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]));

    if (argc > 1)
        n = atoi(argv[1]);
    if (n < 1 || n > MAX_CHILDREN) {
        fprintf(stderr, "Foydalanish: %s [N]   (N = 1..%d)\n", argv[0], MAX_CHILDREN);
        return 2;
    }
    printf("baliq_tugish: %d ta bola jarayon yaratilmoqda (ota PID %d)\n", n,
#ifdef _WIN32
           (int)GetCurrentProcessId());
#else
           (int)getpid());
#endif
    run_parent(n);
    printf("baliq_tugish: hamma bolalar tugadi\n");
    return 0;
}
