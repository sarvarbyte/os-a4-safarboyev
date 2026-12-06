/*
 * zombi.c — demo (faqat Linux): zombi jarayon qanday paydo bo'lishini ko'rsatadi.
 * Bola darhol tugaydi, ota esa 30 soniya wait() qilmaydi. Bu vaqtda bola "zombi"
 * (holati Z): u ishlamaydi va xotira egallamaydi, lekin kernel jadvalida PID va
 * chiqish kodi saqlanib turadi — ota uni o'qib olishini kutadi. Akvariumda bu
 * skelet-baliq. Ota waitpid() qilgach, zombi yo'qoladi.
 */
#include <stdio.h>

#ifdef _WIN32
int main(void)
{
    /* Windows'da zombi tushunchasi yo'q: jarayon tugashi bilan uning yozuvi
     * handle'lar yopilgach o'chadi, "ota kutishi" mexanizmi yo'q. */
    printf("zombi: bu demo faqat Linux uchun (Windows'da zombi jarayonlar yo'q)\n");
    return 0;
}
#else
#include <stdlib.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define ZOMBIE_SECONDS 30   /* ota shuncha vaqt bolani "unutib" turadi */
#define AFTER_SECONDS  5    /* zombi yo'qolgandan keyin dastur yana shuncha ishlaydi */

int main(void)
{
    pid_t child = fork();

    if (child < 0) {
        perror("fork");
        return 1;
    }
    if (child == 0)
        _exit(0);                         /* bola darhol tugaydi */

    printf("zombi: ota PID %d, bola PID %d tugadi.\n", (int)getpid(), (int)child);
    printf("zombi: %d soniya wait() qilmayman — bola zombi (Z) bo'lib turadi.\n", ZOMBIE_SECONDS);
    printf("       Tekshirish: ps -o pid,ppid,stat,comm -p %d\n", (int)child);
    sleep(ZOMBIE_SECONDS);

    /* waitpid — bolaning chiqish kodini o'qiydi, kernel zombi yozuvini o'chiradi */
    if (waitpid(child, NULL, 0) == child)
        printf("zombi: waitpid() qilindi — zombi yo'qoldi.\n");
    sleep(AFTER_SECONDS);
    return 0;
}
#endif
