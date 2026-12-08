/*
 * proc_windows.c — proc.h interfeysining Windows amalga oshirilishi.
 * Jarayonlar ro'yxati ToolHelp32 snapshot'idan, xotira GetProcessMemoryInfo'dan,
 * CPU vaqti GetProcessTimes'dan olinadi. Windows'da signal yo'q: tugatish —
 * TerminateProcess, muzlatish — har bir thread uchun SuspendThread.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <mmsystem.h>

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "proc.h"

#define ERROR_TEXT_LEN   160
#define MAX_STOPPED      64      /* biz muzlatgan jarayonlar ro'yxatining sig'imi */
#define LIST_START_CAP   256     /* ro'yxatning boshlang'ich sig'imi */
#define MAX_SPAWNED      32      /* ikra: bir vaqtda kuzatiladigan bolalar */

/* Oldingi snapshot'dagi bitta jarayonning hisoblagichlari (CPU% va page fault/s uchun) */
typedef struct {
    int                pid;
    unsigned long long cpu_time;   /* kernel + user vaqt, 100 ns birlikda */
    unsigned long long faults;     /* PageFaultCount — boshidan beri jami page fault'lar */
} cpu_sample_t;

/* Kengayadigan CPU vaqtlari jadvali */
typedef struct {
    cpu_sample_t *items;
    int           count;
    int           capacity;
} cpu_table_t;

/* TOKEN_USER uchun to'g'ri tekislangan bufer */
typedef union {
    TOKEN_USER user;
    BYTE       raw[256];
} token_user_buf_t;

static char         last_error[ERROR_TEXT_LEN] = "";
static int          cpu_count = 1;
static BYTE         my_sid[SECURITY_MAX_SID_SIZE];  /* joriy foydalanuvchi SID'i */
static int          my_sid_ok = 0;
static cpu_table_t  prev_cpu;                        /* oldingi snapshot vaqtlari */
static unsigned long long prev_wall = 0;             /* oldingi snapshot paytidagi soat */
static LARGE_INTEGER qpc_freq;                       /* QueryPerformanceCounter chastotasi */

/* Biz SuspendThread bilan muzlatgan PID'lar. Windows'da "to'xtatilgan" holat
 * tushunchasi yo'q, shuning uchun ularni o'zimiz eslab qolamiz. Bu ro'yxatga
 * UI oqimi ham, snapshot oqimi ham murojaat qiladi — mutex bilan himoyalangan. */
static int             stopped_pids[MAX_STOPPED];
static int             stopped_count = 0;
static pthread_mutex_t stopped_lock = PTHREAD_MUTEX_INITIALIZER;

/* Ikra: biz CreateProcess bilan yaratgan bolalar va ularning handle'lari.
 * Faqat UI (asosiy) oqimi ishlatadi — mutex kerak emas. */
typedef struct {
    int    pid;
    HANDLE handle;
} spawned_t;

static spawned_t spawned[MAX_SPAWNED];
static int       spawned_count = 0;

/* Xato matnini printf formatida yozib qo'yadi */
static void set_error(const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vsnprintf(last_error, sizeof(last_error), fmt, args);
    va_end(args);
}

/* Windows xato kodini tushunarli o'zbekcha matnga aylantiradi */
static void set_win_error(const char *action, int pid, DWORD code)
{
    if (code == ERROR_ACCESS_DENIED)
        set_error("Ruxsat yo'q: %s (PID %d)", action, pid);
    else if (code == ERROR_INVALID_PARAMETER)
        set_error("Jarayon topilmadi: PID %d", pid);
    else
        set_error("%s xatosi (PID %d): Windows kodi %lu", action, pid, (unsigned long)code);
}

/* FILETIME (ikki 32-bitli qism) ni bitta 64-bitli songa aylantiradi */
static unsigned long long filetime_to_u64(FILETIME ft)
{
    return ((unsigned long long)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
}

/* Jarayon token'idan egasining SID'ini o'qiydi; 0 = OK */
static int read_token_user(HANDLE process, token_user_buf_t *buf)
{
    HANDLE token;
    DWORD  len = 0;
    BOOL   ok;

    /* Access token — jarayon kimning nomidan ishlayotganini saqlaydi */
    if (!OpenProcessToken(process, TOKEN_QUERY, &token))
        return -1;
    ok = GetTokenInformation(token, TokenUser, buf, sizeof(*buf), &len);
    CloseHandle(token);
    return ok ? 0 : -1;
}

/* ---------------------- PID ro'yxatlari ---------------------- */

/* PID biz muzlatganlar ro'yxatida bormi (chaqiruvchi mutex'ni ushlab turadi) */
static int stopped_index(int pid)
{
    for (int i = 0; i < stopped_count; i++)
        if (stopped_pids[i] == pid)
            return i;
    return -1;
}

/* PID biz muzlatgan jarayonmi (mutex bilan) */
static int is_stopped(int pid)
{
    int found;

    pthread_mutex_lock(&stopped_lock);
    found = stopped_index(pid) >= 0;
    pthread_mutex_unlock(&stopped_lock);
    return found;
}

/* PID'ni muzlatilganlar ro'yxatiga qo'shadi yoki olib tashlaydi */
static void mark_stopped(int pid, int stopped)
{
    int idx;

    pthread_mutex_lock(&stopped_lock);
    idx = stopped_index(pid);
    if (stopped && idx < 0 && stopped_count < MAX_STOPPED)
        stopped_pids[stopped_count++] = pid;
    else if (!stopped && idx >= 0)
        stopped_pids[idx] = stopped_pids[--stopped_count];
    pthread_mutex_unlock(&stopped_lock);
}

/* Hisoblagichlar jadvaliga yangi yozuv qo'shadi; 0 = OK */
static int cpu_table_push(cpu_table_t *t, const cpu_sample_t *sample)
{
    if (t->count == t->capacity) {
        int           new_cap = t->capacity ? t->capacity * 2 : LIST_START_CAP;
        cpu_sample_t *bigger  = realloc(t->items, new_cap * sizeof(*bigger));

        if (bigger == NULL)
            return -1;
        t->items = bigger;
        t->capacity = new_cap;
    }
    t->items[t->count++] = *sample;
    return 0;
}

/* Oldingi snapshot'dagi yozuvni topadi; topilmasa NULL */
static const cpu_sample_t *cpu_table_find(const cpu_table_t *t, int pid)
{
    for (int i = 0; i < t->count; i++)
        if (t->items[i].pid == pid)
            return &t->items[i];
    return NULL;
}

/* Jarayonlar ro'yxatiga bo'sh joy ajratib, unga ko'rsatkich qaytaradi */
static proc_info_t *proc_list_add(proc_list_t *list)
{
    if (list->count == list->capacity) {
        int          new_cap = list->capacity ? list->capacity * 2 : LIST_START_CAP;
        proc_info_t *bigger  = realloc(list->items, new_cap * sizeof(*bigger));

        if (bigger == NULL)
            return NULL;
        list->items = bigger;
        list->capacity = new_cap;
    }
    memset(&list->items[list->count], 0, sizeof(proc_info_t));
    return &list->items[list->count++];
}

/* ---------------------- Asosiy funksiyalar ---------------------- */

/* Platforma qatlamini tayyorlaydi: CPU soni, joriy foydalanuvchi SID'i, soat; 0 = OK */
int proc_init(void)
{
    SYSTEM_INFO      info;
    token_user_buf_t buf;

    GetSystemInfo(&info);
    cpu_count = info.dwNumberOfProcessors > 0 ? (int)info.dwNumberOfProcessors : 1;

    if (read_token_user(GetCurrentProcess(), &buf) == 0)
        my_sid_ok = CopySid(sizeof(my_sid), my_sid, buf.user.User.Sid) ? 1 : 0;

    QueryPerformanceFrequency(&qpc_freq);
    /* Windows'da Sleep() aniqligi standart ~15.6 ms; 30 FPS uchun 1 ms ga tushiramiz */
    timeBeginPeriod(1);
    return 0;
}

/* Platforma qatlami resurslarini bo'shatadi */
void proc_shutdown(void)
{
    timeEndPeriod(1);
    for (int i = 0; i < spawned_count; i++)   /* bolalar ishlashda davom etadi, faqat handle yopiladi */
        CloseHandle(spawned[i].handle);
    spawned_count = 0;
    free(prev_cpu.items);
    memset(&prev_cpu, 0, sizeof(prev_cpu));
    prev_wall = 0;
}

/* Prioritet darajalari (PRIO_MIN..PRIO_MAX) va Windows prioritet sinflari mosligi.
 * REALTIME ataylab yo'q: u tizimning o'zini ham "bo'g'ib" qo'yishi mumkin. */
static const DWORD priority_classes[PRIO_MAX - PRIO_MIN + 1] = {
    IDLE_PRIORITY_CLASS,          /* -2 */
    BELOW_NORMAL_PRIORITY_CLASS,  /* -1 */
    NORMAL_PRIORITY_CLASS,        /*  0 */
    ABOVE_NORMAL_PRIORITY_CLASS,  /*  1 */
    HIGH_PRIORITY_CLASS           /*  2 */
};

/* GetPriorityClass natijasini darajaga aylantiradi (o'qib bo'lmasa — 0) */
static int level_from_class(DWORD cls)
{
    if (cls == REALTIME_PRIORITY_CLASS)
        return PRIO_MAX;
    for (int level = PRIO_MIN; level <= PRIO_MAX; level++)
        if (priority_classes[level - PRIO_MIN] == cls)
            return level;
    return 0;
}

/* Bitta jarayonning RSS, virtual xotira, CPU vaqti, page fault'lar, egasi va
 * prioritetini o'qiydi. sample — keyingi snapshot uchun hisoblagichlar.
 * Ruxsat bo'lmasa (masalan tizim jarayonlari) qiymatlar 0 bo'lib qoladi — bu xato emas. */
static void read_process_details(proc_info_t *info, cpu_sample_t *sample)
{
    HANDLE                     h;
    PROCESS_MEMORY_COUNTERS    mem;
    FILETIME                   created, exited, kernel, user;
    token_user_buf_t           owner;

    h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, (DWORD)info->pid);
    if (h == NULL)
        h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)info->pid);
    if (h == NULL)
        return;

    if (GetProcessMemoryInfo(h, &mem, sizeof(mem))) {
        /* Working set — jarayonning hozir fizik xotirada turgan sahifalari (Linux'dagi RSS) */
        info->rss_kb = (unsigned long)(mem.WorkingSetSize / 1024);
        /* Commit (PagefileUsage) — jarayon ajratib olgan private virtual xotira;
         * uning faqat bir qismi fizik xotirada (working set) turadi */
        info->vm_kb = (unsigned long)(mem.PagefileUsage / 1024);
        /* Page fault — jarayon xotirada yo'q sahifaga murojaat qildi, kernel uni yukladi */
        sample->faults = mem.PageFaultCount;
    }

    /* Kernel + user rejimda sarflangan CPU vaqti */
    if (GetProcessTimes(h, &created, &exited, &kernel, &user))
        sample->cpu_time = filetime_to_u64(kernel) + filetime_to_u64(user);

    if (my_sid_ok && read_token_user(h, &owner) == 0)
        info->is_mine = EqualSid(owner.user.User.Sid, my_sid) ? 1 : 0;

    /* Prioritet sinfi — rejalashtiruvchi shu jarayon thread'lariga qancha CPU berishini belgilaydi */
    info->priority = level_from_class(GetPriorityClass(h));

    CloseHandle(h);
}

/* Jarayon nomini nusxalaydi (sig'masa qirqiladi) va ".exe" qo'shimchasini olib tashlaydi */
static void copy_process_name(char *dst, size_t size, const char *exe_name)
{
    size_t len = strlen(exe_name);

    if (len > size - 1)
        len = size - 1;
    memcpy(dst, exe_name, len);
    dst[len] = '\0';
    if (len > 4 && _stricmp(dst + len - 4, ".exe") == 0)
        dst[len - 4] = '\0';
}

/* Ikki snapshot orasidagi farqdan CPU foizini (bitta yadroga nisbatan, 0..100) va
 * soniyadagi page fault'lar sonini hisoblaydi. wall_delta — 100 ns birlikda. */
static void compute_rates(proc_info_t *info, const cpu_sample_t *now,
                          unsigned long long wall_delta)
{
    const cpu_sample_t *prev = cpu_table_find(&prev_cpu, info->pid);
    double              percent;

    if (wall_delta == 0 || prev == NULL)
        return;                                   /* birinchi snapshot — ikkalasi 0 */
    if (now->cpu_time >= prev->cpu_time) {
        percent = (double)(now->cpu_time - prev->cpu_time) * 100.0 / (double)wall_delta;
        info->cpu_percent = percent > 100.0 ? 100.0 : percent;
    }
    if (now->faults >= prev->faults)
        info->faults_per_sec = (double)(now->faults - prev->faults) / ((double)wall_delta / 1e7);
}

/* ToolHelp32 yozuvidan bitta proc_info_t to'ldiradi; 0 = OK */
static int add_process(proc_list_t *out, cpu_table_t *now_cpu,
                       const PROCESSENTRY32 *entry, unsigned long long wall_delta)
{
    proc_info_t  *info = proc_list_add(out);
    cpu_sample_t  sample;

    if (info == NULL)
        return -1;
    info->pid     = (int)entry->th32ProcessID;
    info->ppid    = (int)entry->th32ParentProcessID;
    info->threads = (int)entry->cntThreads;
    copy_process_name(info->name, sizeof(info->name), entry->szExeFile);
    /* PID 0 (System Idle) va PID 4 (System) — Windows yadrosi jarayonlari */
    info->is_kernel = (info->pid == 0 || info->pid == 4);

    memset(&sample, 0, sizeof(sample));
    sample.pid = info->pid;
    read_process_details(info, &sample);
    compute_rates(info, &sample, wall_delta);

    /* Windows'da zombi yo'q: holat faqat bizning ro'yxat va CPU'dan aniqlanadi */
    if (is_stopped(info->pid))
        info->state = PS_STOPPED;
    else
        info->state = info->cpu_percent > 0.0 ? PS_RUNNING : PS_SLEEPING;

    return cpu_table_push(now_cpu, &sample);
}

/* Hozirgi vaqtni 100 ns birlikda qaytaradi (GetProcessTimes bilan bir xil birlik) */
static unsigned long long wall_clock_now(void)
{
    FILETIME now;

    GetSystemTimeAsFileTime(&now);
    return filetime_to_u64(now);
}

/* Hamma jarayonlarni o'qiydi; 0 = OK */
int proc_snapshot(proc_list_t *out)
{
    HANDLE             snap;
    PROCESSENTRY32     entry;
    cpu_table_t        now_cpu = { NULL, 0, 0 };
    unsigned long long wall = wall_clock_now();
    unsigned long long wall_delta = prev_wall ? wall - prev_wall : 0;
    int                status = 0;

    memset(out, 0, sizeof(*out));
    /* ToolHelp32 — tizimdagi hamma jarayonlarning bir lahzalik "surati" */
    snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        set_error("CreateToolhelp32Snapshot xatosi: kod %lu", (unsigned long)GetLastError());
        return -1;
    }

    entry.dwSize = sizeof(entry);
    if (Process32First(snap, &entry)) {
        do {
            if (add_process(out, &now_cpu, &entry, wall_delta) != 0) {
                set_error("Xotira yetmadi");
                status = -1;
                break;
            }
        } while (Process32Next(snap, &entry));
    }
    CloseHandle(snap);

    /* Joriy vaqtlar keyingi snapshot uchun "oldingi" bo'lib qoladi */
    free(prev_cpu.items);
    prev_cpu = now_cpu;
    prev_wall = wall;

    if (status != 0)
        proc_list_free(out);
    return status;
}

/* Ro'yxat xotirasini bo'shatadi */
void proc_list_free(proc_list_t *list)
{
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

/* Jarayonni tugatadi: TerminateProcess — Linux'dagi SIGKILL'ga o'xshaydi,
 * jarayonga "tozalanish" imkoni berilmaydi. 0 = OK */
int proc_kill(int pid)
{
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, (DWORD)pid);
    BOOL   ok;

    if (h == NULL) {
        set_win_error("tugatish", pid, GetLastError());
        return -1;
    }
    ok = TerminateProcess(h, 1);
    if (!ok)
        set_win_error("tugatish", pid, GetLastError());
    CloseHandle(h);
    if (ok)
        mark_stopped(pid, 0);
    return ok ? 0 : -1;
}

/* Windows'da TerminateProcess allaqachon majburiy — alohida "SIGKILL" yo'q */
int proc_force_kill(int pid)
{
    return proc_kill(pid);
}

/* Jarayonning hamma thread'larini muzlatadi yoki davom ettiradi.
 * Qaytaradi: muvaffaqiyatli o'zgartirilgan thread'lar soni; *err — oxirgi xato kodi. */
static int change_threads(int pid, int suspend, DWORD *err)
{
    HANDLE        snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te;
    int           done = 0;

    *err = ERROR_INVALID_PARAMETER;   /* bitta ham thread topilmasa — jarayon yo'q */
    if (snap == INVALID_HANDLE_VALUE) {
        *err = GetLastError();
        return 0;
    }
    te.dwSize = sizeof(te);
    if (Thread32First(snap, &te)) {
        do {
            HANDLE th;

            if ((int)te.th32OwnerProcessID != pid)
                continue;
            th = OpenThread(THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
            if (th == NULL) {
                *err = GetLastError();
                continue;
            }
            if ((suspend ? SuspendThread(th) : ResumeThread(th)) != (DWORD)-1)
                done++;
            else
                *err = GetLastError();
            CloseHandle(th);
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    return done;
}

/* Jarayonni muzlatadi (SIGSTOP o'rniga SuspendThread); 0 = OK */
int proc_suspend(int pid)
{
    DWORD err;

    /* SuspendThread hisoblagichni oshiradi: ikki marta muzlatmaslik uchun tekshiramiz */
    if (is_stopped(pid))
        return 0;
    if (change_threads(pid, 1, &err) == 0) {
        set_win_error("muzlatish", pid, err);
        return -1;
    }
    mark_stopped(pid, 1);
    return 0;
}

/* Muzlatilgan jarayonni davom ettiradi (SIGCONT o'rniga ResumeThread); 0 = OK */
int proc_resume(int pid)
{
    DWORD err;

    if (change_threads(pid, 0, &err) == 0) {
        set_win_error("davom ettirish", pid, err);
        return -1;
    }
    mark_stopped(pid, 0);
    return 0;
}

/* Oxirgi xato matnini qaytaradi */
const char *proc_last_error(void)
{
    return last_error;
}

/* Joriy jarayonning PID'i */
int proc_self_pid(void)
{
    return (int)GetCurrentProcessId();
}

/* Mantiqiy protsessorlar soni */
int proc_cpu_count(void)
{
    return cpu_count;
}

/* Umumiy va bo'sh fizik xotira (KB); 0 = OK */
int proc_memory_info(unsigned long *total_kb, unsigned long *avail_kb)
{
    MEMORYSTATUSEX status;

    status.dwLength = sizeof(status);
    if (!GlobalMemoryStatusEx(&status)) {
        set_error("GlobalMemoryStatusEx xatosi");
        return -1;
    }
    *total_kb = (unsigned long)(status.ullTotalPhys / 1024);
    *avail_kb = (unsigned long)(status.ullAvailPhys / 1024);
    return 0;
}

/* Monoton soat (soniya): QueryPerformanceCounter — yuqori aniqlikdagi apparat hisoblagich */
double proc_monotonic_time(void)
{
    LARGE_INTEGER now;

    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)qpc_freq.QuadPart;
}

/* ---------------------- Jarayon yaratish (ikra) ---------------------- */

/* Windows'da fork() yo'q: CreateProcess bitta chaqiruvda yangi jarayonni yaratadi
 * VA unga dasturni yuklaydi (Linux'dagi fork + exec birga). Konsol dasturi (ping)
 * yashirin konsolda ishlaydi (CREATE_NO_WINDOW) — akvarium ekrani buzilmasin;
 * Linux'dagi /dev/null ga o'xshash. GUI dasturlar (notepad) o'z oynasini ochadi.
 * Jarayon handle'i saqlab qolinadi: keyin u orqali tugaganini bilamiz. 0 = OK */
int proc_spawn(const char *command, int *pid_out)
{
    char                cmdline[SPAWN_CMD_LEN];
    STARTUPINFOA        si;
    PROCESS_INFORMATION pi;

    if (spawned_count >= MAX_SPAWNED) {
        set_error("Ikra: bir vaqtda ko'pi bilan %d ta bola", MAX_SPAWNED);
        return -1;
    }
    /* CreateProcess buyruq satrini o'zgartirishi mumkin — nusxa beramiz */
    snprintf(cmdline, sizeof(cmdline), "%s", command);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (!CreateProcessA(NULL, cmdline, NULL, NULL, FALSE, CREATE_NO_WINDOW,
                        NULL, NULL, &si, &pi)) {
        DWORD code = GetLastError();

        if (code == ERROR_FILE_NOT_FOUND || code == ERROR_PATH_NOT_FOUND)
            set_error("Buyruq topilmadi: %s", command);
        else
            set_error("CreateProcess xatosi: Windows kodi %lu", (unsigned long)code);
        return -1;
    }
    CloseHandle(pi.hThread);                 /* asosiy thread handle'i kerak emas */
    spawned[spawned_count].pid = (int)pi.dwProcessId;
    spawned[spawned_count].handle = pi.hProcess;
    spawned_count++;
    *pid_out = (int)pi.dwProcessId;
    return 0;
}

/* Biz yaratgan bolalardan tugaganini topadi (Linux'dagi waitpid WNOHANG o'rnida):
 * WaitForSingleObject(h, 0) — kutmasdan "tugadimi?" deb so'raydi. */
int proc_reap(int *pid_out, int *exit_code, int *by_signal)
{
    for (int i = 0; i < spawned_count; i++) {
        DWORD code = 0;

        if (WaitForSingleObject(spawned[i].handle, 0) != WAIT_OBJECT_0)
            continue;                        /* hali ishlayapti */
        GetExitCodeProcess(spawned[i].handle, &code);
        CloseHandle(spawned[i].handle);      /* handle yopilmasa, kernel jarayon yozuvini saqlab turadi */
        *pid_out = spawned[i].pid;
        *exit_code = (int)code;
        *by_signal = 0;                      /* Windows'da signal yo'q */
        spawned[i] = spawned[--spawned_count];
        return 1;
    }
    return 0;
}

/* Ikra menyusi: Windows uchun demo buyruqlar. tools\ yo'li akvarium.exe joylashgan
 * papkadan olinadi (GetModuleFileName), bo'sh joy bo'lsa ham ishlashi uchun qo'shtirnoqda. */
int proc_demo_list(const proc_demo_t **items)
{
    static char        dir[MAX_PATH];
    static char        poyga[SPAWN_CMD_LEN], oila[SPAWN_CMD_LEN];
    static proc_demo_t demos[] = {
        { "Poyga: 3 jarayon bitta yadroda (keyin [ ] bilan prioritet)", NULL,
          60, "3 jarayon CPU 0 uchun navbatda. Birini tanlab ] bosing.",
          "3 jarayon bitta yadro uchun navbatda turdi: rejalashtiruvchi CPU'ni prioritetga qarab bo'ldi." },
        { "Baliq oilasi: 5 bola jarayon, page fault pufakchalari", NULL,
          46, "5 bola xotira olib-qaytaryapti: sariq pufaklar - page fault.",
          "Ota 5 bola yaratdi; har bola xotira olib-qaytardi: har yangi sahifa - page fault." },
        { "Ping: 5 soniya ishlaydi, keyin wait qaytish kodini oladi", "ping -n 6 127.0.0.1",
          5, "PING 127.0.0.1 ga paket yubormoqda; akvarium uni kutyapti.",
          "Bola jarayon ishladi va o'zi tugadi; ota (akvarium) tugashini kutib, natijani oldi." },
        { "Bloknot: ishga tushiruvchi va yetim (orphan) jarayon", "notepad",
          0, "notepad.exe haqiqiy Bloknotni ishga tushirmoqda...",
          "notepad.exe faqat ishga tushiruvchi: Bloknotni yaratib chiqdi - Bloknot otasiz (yetim)." },
        { "Ataylab xato: yo'q dastur - xato qanday ushlanadi", "mavjud_emas_dastur",
          0, "Dastur ishga tushirilmoqda...",
          "CreateProcess xato qaytardi: bunday dastur yo'q, jarayon yaratilmadi. Akvarium yiqilmadi." },
    };
    char *slash;

    if (dir[0] == '\0') {
        GetModuleFileNameA(NULL, dir, sizeof(dir));
        slash = strrchr(dir, '\\');
        if (slash != NULL)
            *slash = '\0';                       /* "...\akvarium.exe" -> "..." */
        snprintf(poyga, sizeof(poyga), "\"%s\\tools\\poyga.exe\" 3", dir);
        snprintf(oila, sizeof(oila), "\"%s\\tools\\baliq_tugish.exe\" 5", dir);
        demos[0].command = poyga;
        demos[1].command = oila;
    }
    *items = demos;
    return (int)(sizeof(demos) / sizeof(demos[0]));
}

/* ---------------------- Prioritet ---------------------- */

/* SetPriorityClass — jarayonning hamma thread'lari uchun asosiy prioritetni
 * o'zgartiradi; rejalashtiruvchi yuqori prioritetli thread'larga avval CPU beradi. 0 = OK */
int proc_set_priority(int pid, int level)
{
    HANDLE h;
    BOOL   ok;

    if (level < PRIO_MIN || level > PRIO_MAX) {
        set_error("Prioritet chegaradan tashqarida: %d", level);
        return -1;
    }
    h = OpenProcess(PROCESS_SET_INFORMATION, FALSE, (DWORD)pid);
    if (h == NULL) {
        set_win_error("prioritet", pid, GetLastError());
        return -1;
    }
    ok = SetPriorityClass(h, priority_classes[level - PRIO_MIN]);
    if (!ok)
        set_win_error("prioritet", pid, GetLastError());
    CloseHandle(h);
    return ok ? 0 : -1;
}

/* Oqimni uxlatadi (Sleep millisekund qabul qiladi) */
void proc_sleep(double seconds)
{
    if (seconds > 0.0)
        Sleep((DWORD)(seconds * 1000.0));
}
