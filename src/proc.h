/*
 * proc.h — platformadan mustaqil jarayon interfeysi.
 * Akvariumning umumiy qismi faqat shu faylni biladi; amalga oshirish
 * Linux'da proc_linux.c (/proc), Windows'da proc_windows.c (Windows API) da.
 */
#ifndef PROC_H
#define PROC_H

/* Jarayon holati (OS tushunchasi: jarayon holatlari diagrammasi) */
typedef enum {
    PS_RUNNING,   /* R */
    PS_SLEEPING,  /* S, D, I */
    PS_STOPPED,   /* T, t */
    PS_ZOMBIE,    /* Z */
    PS_UNKNOWN
} proc_state_t;

/* Bitta jarayon haqidagi ma'lumot (bitta baliq shundan yasaladi) */
typedef struct {
    int           pid;
    int           ppid;
    char          name[64];
    proc_state_t  state;
    unsigned long rss_kb;       /* rezident xotira, KB */
    double        cpu_percent;  /* oxirgi oraliqdagi CPU %, 0..100*ncpu emas — 0..100 ga normallangan */
    int           threads;
    int           is_mine;      /* joriy foydalanuvchiga tegishlimi */
    int           is_kernel;    /* Linux: kernel thread (ppid==2 yoki pid==2) */
    int           priority;     /* rejalashtiruvchi prioriteti: PRIO_MIN..PRIO_MAX, 0 — oddiy */
    unsigned long vm_kb;        /* virtual xotira, KB (Linux: VSZ; Windows: commit — ajratilgan private xotira) */
    double        faults_per_sec; /* page fault'lar soni / soniya (ikki snapshot orasida; birinchisida 0) */
} proc_info_t;

/* Prioritet darajalari — ikkala platforma uchun umumiy shkala.
 * Linux: nice qiymati (19 .. -20), Windows: prioritet sinfi (IDLE .. HIGH). */
#define PRIO_MIN   (-2)   /* eng past:   nice 19  / IDLE_PRIORITY_CLASS         */
#define PRIO_MAX   2      /* eng yuqori: nice -10 / HIGH_PRIORITY_CLASS         */

/* Jarayonlar ro'yxati — dinamik massiv */
typedef struct {
    proc_info_t *items;
    int          count;
    int          capacity;
} proc_list_t;

int  proc_init(void);                       /* 0 = OK */
void proc_shutdown(void);
int  proc_snapshot(proc_list_t *out);       /* hamma jarayonlarni o'qiydi; 0 = OK */
void proc_list_free(proc_list_t *list);

/* Quyidagilar 0 qaytaradi (OK) yoki xato kodi; xato matnini proc_last_error() beradi */
int  proc_kill(int pid);
int  proc_suspend(int pid);
int  proc_resume(int pid);
const char *proc_last_error(void);

int  proc_self_pid(void);
int  proc_cpu_count(void);

/* ---- TZ 2.2 interfeysiga qo'shimchalar (sababi PROGRESS.md da) ---- */

/* Majburiy tugatish (Linux: SIGKILL — ushlab bo'lmaydi; Windows: TerminateProcess); 0 = OK */
int    proc_force_kill(int pid);

/* Tizimdagi umumiy va bo'sh fizik xotira, KB; 0 = OK */
int    proc_memory_info(unsigned long *total_kb, unsigned long *avail_kb);

/* Monoton soat, soniyada (kadr vaqtini o'lchash uchun; tizim vaqti o'zgarsa ham orqaga ketmaydi) */
double proc_monotonic_time(void);

/* Joriy oqimni berilgan soniyaga uxlatadi */
void   proc_sleep(double seconds);

/* ---- Jarayon yaratish va kutish ("ikra" — n tugmasi) ---- */

#define SPAWN_CMD_LEN      600   /* buyruq satrining eng katta uzunligi (to'liq yo'l sig'sin) */
#define SPAWN_MAX_ARGS     16    /* Linux: argv dagi so'zlar soni (NULL bilan) */
#define SPAWN_EXEC_FAILED  127   /* exec bajarilmasa bola shu kod bilan chiqadi (shell'lardagi kabi) */

/* Buyruqni yangi bola jarayon sifatida ishga tushiradi
 * (Linux: fork() + execvp(); Windows: CreateProcess()). *pid_out — bolaning PID'i; 0 = OK */
int    proc_spawn(const char *command, int *pid_out);

/* Biz yaratgan bolalardan biri tugagan bo'lsa, uni "yig'ib oladi" (Linux: waitpid(WNOHANG),
 * Windows: WaitForSingleObject(0) + GetExitCodeProcess). Bloklanmaydi.
 * Qaytaradi: 1 — bitta bola tugadi (*pid_out, *exit_code to'ldiriladi), 0 — tugagan bola yo'q.
 * *by_signal — 1 bo'lsa jarayon signal bilan o'ldirilgan, *exit_code esa signal raqami. */
int    proc_reap(int *pid_out, int *exit_code, int *by_signal);

/* Ikra menyusidagi tayyor demo: ekrandagi nom va ishga tushiriladigan buyruq */
typedef struct {
    const char *title;
    const char *command;
    int         seconds;   /* taxminan qancha ishlaydi (0 — oldindan noma'lum, masalan bloknot) */
    const char *doing;     /* ishlayotganda "Ishlamoqda" oynasida: hozir nima bo'lyapti */
    const char *note;      /* tugagach "Natija" oynasida: bu demo nimani ko'rsatdi */
} proc_demo_t;

/* Shu platformaga mos demo buyruqlar ro'yxati (tools/ yo'li dastur papkasidan
 * hisoblanadi — akvarium qaysi papkadan ochilganidan qat'i nazar ishlaydi).
 * *items — massivga ko'rsatkich; qaytaradi: elementlar soni. */
int    proc_demo_list(const proc_demo_t **items);

/* ---- Rejalashtiruvchi: prioritet ([ va ] tugmalari) ---- */

/* Jarayon prioritetini o'rnatadi (level: PRIO_MIN..PRIO_MAX). Linux: setpriority() — nice;
 * Windows: SetPriorityClass(). Linux'da prioritetni OSHIRISH faqat root'ga ruxsat. 0 = OK */
int    proc_set_priority(int pid, int level);

#endif /* PROC_H */
