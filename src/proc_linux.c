/*
 * proc_linux.c — proc.h interfeysining Linux amalga oshirilishi.
 * Ma'lumot /proc virtual fayl tizimidan o'qiladi: u diskda emas, kernel uni
 * har o'qilganda xotiradan "yasab" beradi. Signallar kill() bilan yuboriladi.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "proc.h"

#define ERROR_TEXT_LEN   160
#define LIST_START_CAP   256
#define PATH_LEN         64
#define LINE_LEN         512
#define PATH_MAX_LEN     512     /* /proc/self/exe dan o'qiladigan yo'l uchun */

/* Oldingi snapshot'dagi bitta jarayonning hisoblagichlari (CPU% va page fault/s uchun) */
typedef struct {
    int                pid;
    unsigned long long ticks;   /* utime + stime */
    unsigned long long faults;  /* minflt + majflt — boshidan beri jami page fault'lar */
} cpu_sample_t;

typedef struct {
    cpu_sample_t *items;
    int           count;
    int           capacity;
} cpu_table_t;

static char               last_error[ERROR_TEXT_LEN] = "";
static int                cpu_count = 1;
static long               page_kb = 4;        /* bitta xotira sahifasi, KB */
static cpu_table_t        prev_cpu;
static unsigned long long prev_total = 0;     /* oldingi /proc/stat yig'indisi */
static double             prev_time = 0.0;    /* oldingi snapshot vaqti (monoton soat), s */

/* Xato matnini printf formatida yozib qo'yadi */
static void set_error(const char *fmt, ...)
{
    va_list args;

    va_start(args, fmt);
    vsnprintf(last_error, sizeof(last_error), fmt, args);
    va_end(args);
}

/* Faylning birinchi qatorini o'qiydi; 0 = OK (fayl yo'q bo'lsa -1 — jarayon tugagan) */
static int read_first_line(const char *path, char *buf, size_t size)
{
    FILE *f = fopen(path, "r");
    int   ok;

    if (f == NULL)
        return -1;
    ok = fgets(buf, (int)size, f) != NULL;
    fclose(f);
    return ok ? 0 : -1;
}

/* Satr faqat raqamlardan iboratmi (/proc ichidagi PID papkalari shunday) */
static int is_number(const char *s)
{
    if (*s == '\0')
        return 0;
    for (; *s; s++)
        if (*s < '0' || *s > '9')
            return 0;
    return 1;
}

/* Hisoblagichlar jadvaliga yozuv qo'shadi; 0 = OK */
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

/* Ro'yxatga bo'sh joy ajratib, unga ko'rsatkich qaytaradi */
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

/* Platforma qatlamini tayyorlaydi; 0 = OK */
int proc_init(void)
{
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    long page = sysconf(_SC_PAGESIZE);

    cpu_count = n > 0 ? (int)n : 1;
    page_kb = page > 0 ? page / 1024 : 4;
    return 0;
}

/* Platforma qatlami resurslarini bo'shatadi */
void proc_shutdown(void)
{
    free(prev_cpu.items);
    memset(&prev_cpu, 0, sizeof(prev_cpu));
    prev_total = 0;
    prev_time = 0.0;
}

/* /proc/stat birinchi "cpu" qatori — hamma yadrolarning umumiy vaqti (tick) */
static unsigned long long read_total_cpu_ticks(void)
{
    char               line[LINE_LEN];
    unsigned long long v[8] = { 0 };
    unsigned long long sum = 0;

    if (read_first_line("/proc/stat", line, sizeof(line)) != 0)
        return 0;
    /* user nice system idle iowait irq softirq steal */
    sscanf(line, "cpu %llu %llu %llu %llu %llu %llu %llu %llu",
           &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
    for (int i = 0; i < 8; i++)
        sum += v[i];
    return sum;
}

/* /proc/PID/stat dagi holat harfini proc_state_t ga aylantiradi */
static proc_state_t state_from_char(char c)
{
    switch (c) {
    case 'R':                     return PS_RUNNING;
    case 'S': case 'D': case 'I': return PS_SLEEPING;
    case 'T': case 't':           return PS_STOPPED;
    case 'Z':                     return PS_ZOMBIE;
    default:                      return PS_UNKNOWN;
    }
}

/* Prioritet darajalari (PRIO_MIN..PRIO_MAX) uchun nice qiymatlari.
 * nice: -20 (eng yuqori) .. 19 (eng past); kichik nice — rejalashtiruvchidan ko'proq CPU ulushi. */
static const int level_nice[PRIO_MAX - PRIO_MIN + 1] = { 19, 5, 0, -5, -10 };

/* nice qiymatini darajaga aylantiradi */
static int level_from_nice(int nice)
{
    if (nice <= -10) return 2;
    if (nice < 0)    return 1;
    if (nice == 0)   return 0;
    if (nice < 10)   return -1;
    return -2;
}

/* /proc/PID/stat — kernel har bir jarayon uchun yaratadigan virtual fayl.
 * Undan holat, PPID, page fault'lar, CPU vaqti, nice, thread'lar va virtual
 * xotira hajmini o'qiydi; sample — keyingi snapshot uchun hisoblagichlar. 0 = OK */
static int read_stat_file(proc_info_t *info, cpu_sample_t *sample)
{
    char          path[PATH_LEN];
    char          line[LINE_LEN];
    char         *after_name;
    char          state_char;
    unsigned long minflt = 0, majflt = 0, utime = 0, stime = 0, vsize = 0;
    long          nice = 0, threads = 0;

    snprintf(path, sizeof(path), "/proc/%d/stat", info->pid);
    if (read_first_line(path, line, sizeof(line)) != 0)
        return -1;

    /* Nom qavs ichida va bo'sh joy yoki ')' saqlashi mumkin, shuning uchun
     * OXIRGI ')' dan keyingi qismni tahlil qilamiz. */
    after_name = strrchr(line, ')');
    if (after_name == NULL)
        return -1;

    /* Maydonlar: 3 holat, 4 ppid, 10 minflt (kichik page fault — sahifa xotirada bor edi),
     * 12 majflt (katta page fault — sahifa diskdan o'qildi), 14 utime, 15 stime,
     * 19 nice, 20 num_threads, 23 vsize (virtual xotira, bayt) */
    if (sscanf(after_name + 2,
               "%c %d %*d %*d %*d %*d %*u %lu %*u %lu %*u %lu %lu %*d %*d %*d %ld %ld %*d %*llu %lu",
               &state_char, &info->ppid, &minflt, &majflt, &utime, &stime,
               &nice, &threads, &vsize) != 9)
        return -1;

    info->state    = state_from_char(state_char);
    info->threads  = (int)threads;
    info->priority = level_from_nice((int)nice);
    info->vm_kb    = vsize / 1024;
    sample->ticks  = (unsigned long long)utime + stime;
    sample->faults = (unsigned long long)minflt + majflt;
    return 0;
}

/* Jarayon nomi (/proc/PID/comm), RSS (/proc/PID/statm) va egasini o'qiydi */
static void read_extra_files(proc_info_t *info)
{
    char          path[PATH_LEN];
    char          line[LINE_LEN];
    unsigned long resident_pages = 0;
    struct stat   st;

    snprintf(path, sizeof(path), "/proc/%d/comm", info->pid);
    if (read_first_line(path, line, sizeof(line)) == 0) {
        line[strcspn(line, "\n")] = '\0';
        snprintf(info->name, sizeof(info->name), "%s", line);
    }

    /* statm: 2-maydon — xotirada turgan sahifalar soni (RSS) */
    snprintf(path, sizeof(path), "/proc/%d/statm", info->pid);
    if (read_first_line(path, line, sizeof(line)) == 0 &&
        sscanf(line, "%*lu %lu", &resident_pages) == 1)
        info->rss_kb = resident_pages * (unsigned long)page_kb;

    /* /proc/PID papkasining egasi — jarayon egasi (UID) */
    snprintf(path, sizeof(path), "/proc/%d", info->pid);
    if (stat(path, &st) == 0)
        info->is_mine = (st.st_uid == getuid());
}

/* Ikki snapshot orasidagi farqdan:
 *   CPU% = (Δ jarayon tick / Δ umumiy tick) × 100 × ncpu, 100 bilan cheklangan;
 *   page fault/s = Δ fault'lar / o'tgan soniyalar. */
static void compute_rates(proc_info_t *info, const cpu_sample_t *now,
                          unsigned long long total_delta, double seconds)
{
    const cpu_sample_t *prev = cpu_table_find(&prev_cpu, info->pid);
    double              percent;

    if (prev == NULL)
        return;                                   /* birinchi snapshot — ikkalasi 0 */
    if (total_delta > 0 && now->ticks >= prev->ticks) {
        percent = (double)(now->ticks - prev->ticks) / (double)total_delta * 100.0 * cpu_count;
        info->cpu_percent = percent > 100.0 ? 100.0 : percent;
    }
    if (seconds > 0.0 && now->faults >= prev->faults)
        info->faults_per_sec = (double)(now->faults - prev->faults) / seconds;
}

/* Bitta jarayonni o'qib ro'yxatga qo'shadi.
 * Qaytaradi: 0 = OK, 1 = jarayon o'qish paytida yo'qoldi (xato emas), -1 = xotira yetmadi */
static int add_process(proc_list_t *out, cpu_table_t *now_cpu, int pid,
                       unsigned long long total_delta, double seconds)
{
    proc_info_t   info;
    cpu_sample_t  sample;
    proc_info_t  *slot;

    memset(&info, 0, sizeof(info));
    memset(&sample, 0, sizeof(sample));
    info.pid = pid;
    sample.pid = pid;
    if (read_stat_file(&info, &sample) != 0)
        return 1;
    read_extra_files(&info);
    info.is_kernel = (info.pid == 2 || info.ppid == 2);   /* kthreadd va uning bolalari */
    compute_rates(&info, &sample, total_delta, seconds);

    slot = proc_list_add(out);
    if (slot == NULL)
        return -1;
    *slot = info;
    return cpu_table_push(now_cpu, &sample);
}

/* Hamma jarayonlarni /proc dan o'qiydi; 0 = OK */
int proc_snapshot(proc_list_t *out)
{
    DIR               *dir;
    struct dirent     *ent;
    cpu_table_t        now_cpu = { NULL, 0, 0 };
    unsigned long long total = read_total_cpu_ticks();
    unsigned long long total_delta = (prev_total && total > prev_total) ? total - prev_total : 0;
    double             now = proc_monotonic_time();
    double             seconds = prev_time > 0.0 ? now - prev_time : 0.0;
    int                status = 0;

    memset(out, 0, sizeof(*out));
    dir = opendir("/proc");
    if (dir == NULL) {
        set_error("/proc ochilmadi: %s", strerror(errno));
        return -1;
    }
    /* /proc dagi har bir raqamli papka — bitta jarayon (PID) */
    while ((ent = readdir(dir)) != NULL) {
        if (!is_number(ent->d_name))
            continue;
        if (add_process(out, &now_cpu, atoi(ent->d_name), total_delta, seconds) < 0) {
            set_error("Xotira yetmadi");
            status = -1;
            break;
        }
    }
    closedir(dir);

    free(prev_cpu.items);
    prev_cpu = now_cpu;
    prev_total = total;
    prev_time = now;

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

/* kill() tizim chaqiruvi bilan signal yuboradi; 0 = OK */
static int send_signal(int pid, int sig, const char *action)
{
    if (kill((pid_t)pid, sig) == 0)
        return 0;
    if (errno == EPERM)
        set_error("Ruxsat yo'q: %s (PID %d)", action, pid);
    else if (errno == ESRCH)
        set_error("Jarayon topilmadi: PID %d", pid);
    else
        set_error("%s xatosi (PID %d): %s", action, pid, strerror(errno));
    return -1;
}

/* SIGTERM — "iltimos, tugat": jarayon uni ushlab, tozalanib chiqishi mumkin */
int proc_kill(int pid)
{
    return send_signal(pid, SIGTERM, "tugatish");
}

/* SIGKILL — kernel jarayonni darhol o'chiradi; uni ushlab ham, e'tiborsiz qoldirib ham bo'lmaydi */
int proc_force_kill(int pid)
{
    return send_signal(pid, SIGKILL, "majburan tugatish");
}

/* SIGSTOP — jarayonni to'xtatadi; uni ushlab ham, e'tiborsiz qoldirib ham bo'lmaydi */
int proc_suspend(int pid)
{
    return send_signal(pid, SIGSTOP, "muzlatish");
}

/* SIGCONT — to'xtatilgan jarayonni davom ettiradi */
int proc_resume(int pid)
{
    return send_signal(pid, SIGCONT, "davom ettirish");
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
    return cpu_count;
}

/* /proc/meminfo dan MemTotal va MemAvailable ni o'qiydi; 0 = OK */
int proc_memory_info(unsigned long *total_kb, unsigned long *avail_kb)
{
    FILE *f = fopen("/proc/meminfo", "r");
    char  line[LINE_LEN];
    int   found = 0;

    if (f == NULL) {
        set_error("/proc/meminfo ochilmadi");
        return -1;
    }
    while (fgets(line, sizeof(line), f) != NULL && found < 2) {
        if (sscanf(line, "MemTotal: %lu", total_kb) == 1)
            found++;
        else if (sscanf(line, "MemAvailable: %lu", avail_kb) == 1)
            found++;
    }
    fclose(f);
    return found == 2 ? 0 : -1;
}

/* Monoton soat (soniya): CLOCK_MONOTONIC tizim vaqti o'zgarsa ham orqaga ketmaydi */
double proc_monotonic_time(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* ---------------------- Jarayon yaratish (ikra) ---------------------- */

/* Buyruq satrini bo'sh joylar bo'yicha so'zlarga ajratadi (argv). buf o'zgartiriladi.
 * Qaytaradi: so'zlar soni (argv oxiri NULL bilan tugaydi). Qo'shtirnoq qo'llab-quvvatlanmaydi. */
static int split_command(char *buf, char *argv[], int max_args)
{
    int   argc = 0;
    char *word = strtok(buf, " \t");

    while (word != NULL && argc < max_args - 1) {
        argv[argc++] = word;
        word = strtok(NULL, " \t");
    }
    argv[argc] = NULL;
    return argc;
}

/* fork() — joriy jarayonning nusxasini yaratadi (bola). Bola execvp() bilan o'z
 * "tanasini" yangi dasturga almashtiradi; PID o'zgarmaydi. 0 = OK */
int proc_spawn(const char *command, int *pid_out)
{
    char  buf[SPAWN_CMD_LEN];
    char *argv[SPAWN_MAX_ARGS];
    pid_t pid;

    snprintf(buf, sizeof(buf), "%s", command);
    if (split_command(buf, argv, SPAWN_MAX_ARGS) == 0) {
        set_error("Buyruq bo'sh");
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        set_error("fork() xatosi: %s", strerror(errno));
        return -1;
    }
    if (pid == 0) {
        /* --- BOLA jarayon --- terminalni akvarium chizmoqda, shuning uchun
         * bolaning kirish/chiqishi /dev/null ga yo'naltiriladi */
        int null_fd = open("/dev/null", O_RDWR);

        if (null_fd >= 0) {
            dup2(null_fd, STDIN_FILENO);
            dup2(null_fd, STDOUT_FILENO);
            dup2(null_fd, STDERR_FILENO);
            close(null_fd);
        }
        execvp(argv[0], argv);
        _exit(SPAWN_EXEC_FAILED);   /* exec muvaffaqiyatli bo'lsa, bu qatorga hech qachon yetmaydi */
    }
    /* --- OTA jarayon (akvarium) --- */
    *pid_out = (int)pid;
    return 0;
}

/* waitpid(-1, WNOHANG) — tugagan bolaning qaytish kodini oladi va uni jarayonlar
 * jadvalidan o'chiradi. Shu chaqirilmaguncha tugagan bola ZOMBI bo'lib turadi. */
int proc_reap(int *pid_out, int *exit_code, int *by_signal)
{
    int   status;
    pid_t pid = waitpid(-1, &status, WNOHANG);

    if (pid <= 0)
        return 0;                   /* tugagan bola yo'q (yoki bolalar umuman yo'q) */
    *pid_out = (int)pid;
    *by_signal = WIFSIGNALED(status) ? 1 : 0;
    *exit_code = *by_signal ? WTERMSIG(status) : WEXITSTATUS(status);
    return 1;
}

/* Ikra menyusi: Linux uchun demo buyruqlar. tools/ yo'li dastur faylining papkasidan
 * olinadi: /proc/self/exe — joriy jarayon dasturiga ko'rsatuvchi simvolik havola.
 * Eslatma: buyruq bo'sh joy bo'yicha bo'linadi, papka nomida bo'sh joy bo'lmasin. */
int proc_demo_list(const proc_demo_t **items)
{
    static char        dir[PATH_MAX_LEN];
    static char        poyga[SPAWN_CMD_LEN], oila[SPAWN_CMD_LEN], zombi[SPAWN_CMD_LEN];
    static proc_demo_t demos[] = {
        { "Poyga: 3 jarayon bitta yadroda (keyin [ ] bilan prioritet)", NULL,
          60, "3 jarayon CPU 0 uchun navbatda. Birini tanlab ] bosing.",
          "3 jarayon bitta yadro uchun navbatda turdi: rejalashtiruvchi CPU'ni nice'ga qarab bo'ldi." },
        { "Baliq oilasi: 5 bola jarayon (fork), page fault pufakchalari", NULL,
          46, "5 bola xotira olib-qaytaryapti: sariq pufaklar - page fault.",
          "Ota fork bilan 5 bola yaratdi; har bola xotira olib-qaytardi: har yangi sahifa - page fault." },
        { "Zombi: bola tugaydi, ota 30 s wait qilmaydi", NULL,
          35, "Bola tugadi, ota wait qilmayapti: bola zombi (Z) holatida.",
          "Bola tugadi, lekin ota wait qilmaguncha u zombi (Z) bo'lib jadvalda qoldi." },
        { "Sleep: 5 soniya uxlaydi, keyin wait qaytish kodini oladi", "sleep 5",
          5, "Bola uxlayapti (S holati); akvarium uning tugashini kutyapti.",
          "Bola 5 s uxladi (S holati) va o'zi tugadi; ota (akvarium) wait bilan kodini oldi." },
        { "Ataylab xato: yo'q dastur - exec xatosi (kod 127)", "mavjud_emas_dastur",
          0, "Dastur ishga tushirilmoqda...",
          "fork muvaffaqiyatli, lekin exec dasturni topmadi - bola 127 kodi bilan chiqdi." },
    };

    if (dir[0] == '\0') {
        ssize_t len = readlink("/proc/self/exe", dir, sizeof(dir) - 1);
        char   *slash;

        dir[len > 0 ? len : 0] = '\0';
        slash = strrchr(dir, '/');
        if (slash != NULL)
            *slash = '\0';                       /* ".../akvarium" -> "..." */
        snprintf(poyga, sizeof(poyga), "%s/tools/poyga 3", dir);
        snprintf(oila, sizeof(oila), "%s/tools/baliq_tugish 5", dir);
        snprintf(zombi, sizeof(zombi), "%s/tools/zombi", dir);
        demos[0].command = poyga;
        demos[1].command = oila;
        demos[2].command = zombi;
    }
    *items = demos;
    return (int)(sizeof(demos) / sizeof(demos[0]));
}

/* ---------------------- Prioritet ---------------------- */

/* setpriority(PRIO_PROCESS) — jarayonning nice qiymatini o'rnatadi. CFS rejalashtiruvchisi
 * CPU vaqtini nice'ga bog'liq "og'irlik" bo'yicha taqsimlaydi. Oddiy foydalanuvchi
 * nice'ni faqat oshira (prioritetni pasaytira) oladi; kamaytirish uchun root kerak. 0 = OK */
int proc_set_priority(int pid, int level)
{
    if (level < PRIO_MIN || level > PRIO_MAX) {
        set_error("Prioritet chegaradan tashqarida: %d", level);
        return -1;
    }
    if (setpriority(PRIO_PROCESS, (id_t)pid, level_nice[level - PRIO_MIN]) == 0)
        return 0;
    if (errno == EACCES || errno == EPERM)
        set_error("Ruxsat yo'q: prioritet (PID %d) - nice'ni kamaytirish faqat root'ga", pid);
    else if (errno == ESRCH)
        set_error("Jarayon topilmadi: PID %d", pid);
    else
        set_error("setpriority xatosi (PID %d): %s", pid, strerror(errno));
    return -1;
}

/* Oqimni nanosleep bilan uxlatadi */
void proc_sleep(double seconds)
{
    struct timespec ts;

    if (seconds <= 0.0)
        return;
    ts.tv_sec  = (time_t)seconds;
    ts.tv_nsec = (long)((seconds - (double)ts.tv_sec) * 1e9);
    nanosleep(&ts, NULL);
}
