# Himoyaga tayyorgarlik — ehtimoliy savollar va javoblar

### 1. Jarayon nima va u dasturdan nimasi bilan farq qiladi?
Dastur — diskdagi fayl (passiv). Jarayon — ishlayotgan dastur: o'z manzil maydoni, PID'i, thread'lari, ochiq fayllari va holati bor. Bitta dasturdan bir nechta jarayon bo'lishi mumkin (masalan, `baliq_tugish` ning 5 ta bolasi).

### 2. PID va PPID nima? Oila boshini qanday topasiz?
PID — jarayon raqami, PPID — uni yaratgan ota jarayon raqami. `aquarium.c: family_head` PPID zanjiri bo'ylab yuqoriga chiqadi va "ildiz"dan (PID 0/1/2 yoki otasi snapshot'da yo'q jarayon) bitta oldingi jarayonda to'xtaydi. Rang shu PID'dan hash bilan olinadi.

### 3. Linux'da jarayonlar ro'yxatini qayerdan olasiz?
`/proc` — kernel xotirada yaratadigan virtual fayl tizimi. Har bir raqamli papka bitta jarayon: `/proc/PID/stat` (holat, PPID, utime/stime, thread'lar), `comm` (nom), `statm` (RSS sahifalarda). Umumiy CPU — `/proc/stat`, xotira — `/proc/meminfo`.

### 4. Windows'da-chi?
`CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS)` + `Process32First/Next` (PID, PPID, nom, thread'lar soni). Xotira — `GetProcessMemoryInfo` (WorkingSetSize), CPU vaqti — `GetProcessTimes`, egasi — access token'dagi SID.

### 5. CPU% qanday hisoblanadi?
Bitta o'lchovdan CPU% chiqmaydi — ikki snapshot orasidagi farq kerak: `Δ(jarayon CPU vaqti) / Δ(real vaqt) × 100`. Biz uni bitta yadroga nisbatan hisoblaymiz va 100 bilan cheklaymiz (PROGRESS.md, 8-qaror). Shu sabab `--list` 0.5 s oraliqda ikki marta o'lchaydi.

### 6. RSS nima? Nega VSZ emas?
RSS (Resident Set Size) — jarayonning hozir fizik RAM'dagi sahifalari. VSZ — butun virtual manzil maydoni, unga ishlatilmagan, ajratilgan, lekin tegilmagan xotira ham kiradi. Baliq kattaligi haqiqiy RAM yukini ko'rsatishi kerak, shuning uchun RSS. `baliq_tugish` da `memset` aynan shuning uchun: tegilmagan `malloc` RSS'ni oshirmaydi.

### 7. Jarayon holatlari qanday? Akvariumda ular qanday ko'rinadi?
R — ishlayapti, S — uxlayapti (kutyapti), T — to'xtatilgan (SIGSTOP), Z — zombi. T — muzlagan ko'k-oq baliq `*` bilan, Z — qumga cho'kkan skelet, tugagan jarayon — ag'darilgan baliq (ko'zi `x`).

### 8. Zombi jarayon nima va u nega paydo bo'ladi?
Bola tugagan, lekin ota hali `wait()` qilib uning chiqish kodini o'qimagan. Kernel PID va chiqish kodini saqlab turadi. Zombi CPU va xotira ishlatmaydi, faqat jadvaldagi yozuv. Ota `waitpid()` qilsa yoki o'zi tugasa (bola init'ga o'tadi va u `wait` qiladi), zombi yo'qoladi. Demo: `tools/zombi.c`.

### 9. Windows'da nega zombi yo'q?
Windows'da "ota kutishi" mexanizmi yo'q: jarayon obyekti unga ochiq handle'lar bor ekan yashaydi, chiqish kodi `GetExitCodeProcess` bilan istalgan handle egasi tomonidan olinadi. Toolhelp ro'yxatida tugagan jarayon ko'rinmaydi.

### 10. `fork()` va `CreateProcess()` farqi?
`fork()` joriy jarayonning nusxasini yaratadi (copy-on-write), ikkalasi ham `fork()` dan keyingi qatordan davom etadi; bolada u 0 qaytaradi. Yangi dastur kerak bo'lsa keyin `exec()`. `CreateProcess()` darhol yangi dasturni ishga tushiradi, nusxa yo'q. Shuning uchun `baliq_tugish` Windows'da o'zini `--child` argumenti bilan qayta ishga tushiradi.

### 11. SIGTERM va SIGKILL farqi? Nega avval SIGTERM?
SIGTERM — "iltimos, tugat": jarayon uni ushlab, ma'lumotlarini saqlab chiqishi (yoki e'tiborsiz qoldirishi) mumkin. SIGKILL ni ushlab bo'lmaydi — kernel darhol o'chiradi, saqlash imkoni yo'q. Shuning uchun avval SIGTERM, 2 s dan keyin hali tirik bo'lsa SIGKILL taklif qilinadi (`ui.c: ui_tick`).

### 12. SIGSTOP / SIGCONT Windows'da qanday qilingan?
Windows'da bunday signal yo'q. `CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD)` bilan jarayonning hamma thread'lari topiladi va har biriga `SuspendThread` / `ResumeThread` chaqiriladi. Windows "to'xtatilgan" holatni bermaydi, shuning uchun muzlatilgan PID'lar ro'yxatini o'zimiz yuritamiz (mutex bilan).

### 13. Ruxsat bo'lmasa nima bo'ladi?
Linux'da `kill()` `-1` qaytaradi, `errno = EPERM`; Windows'da `OpenProcess` `ERROR_ACCESS_DENIED` beradi. Ikkala holatda `proc_last_error()` "Ruxsat yo'q: ..." matnini qaytaradi va u jurnalga yoziladi — dastur yiqilmaydi.

### 14. Qanday xavfsizlik cheklovlari qo'ydingiz?
PID 0 va 1 (tizim), akvariumning o'zi va uning otasi (terminal) uchun `k` va `s` rad etiladi (`ui.c: protection_reason`). `k` doim `[y/n]` tasdiqini so'raydi. Dastur administrator huquqini so'ramaydi.

### 15. Nega snapshot alohida thread'da?
Jarayonlarni o'qish (yuzlab fayllar yoki API chaqiruvlari) 10–50 ms olishi mumkin. Agar u chizish sikli ichida bo'lsa, animatsiya har soniyada "qotib qolardi". Shuning uchun `snapshot.c` da alohida pthread snapshot oladi, asosiy sikl esa 30 FPS'da chizishda davom etadi.

### 16. Thread'lar ma'lumotni qanday almashadi? Race condition bormi?
Double buffer: snapshot thread'i yangi ro'yxatni o'zining xotirasida to'liq tayyorlaydi, keyin mutex ostida faqat ko'rsatkichni "tayyor" joyga qo'yadi. Asosiy sikl mutex ostida uni olib ketadi (egalik topshiriladi). Mutex ostida hech qachon sekin ish qilinmaydi, bir xil ma'lumotni ikki thread bir vaqtda o'zgartirmaydi.

### 17. FPS qanday ta'minlanadi va nega ekran miltillamaydi?
Sikl "keyingi kadr vaqti" usulida: `next += 1/fps`, qolgan vaqt `proc_sleep` bilan uxlanadi — kadr sekin chiqsa keyingisi kompensatsiya qiladi. Standart 120 FPS (`--fps 10..240`). Harakat `dt` (o'tgan vaqt) ga ko'paytiriladi, shuning uchun FPS o'zgarsa ham baliqlar tezligi o'zgarmaydi. Miltillamaslik: `erase()`/`clear()` ishlatilmaydi, har katak qayta yoziladi va `wnoutrefresh` + `doupdate` bilan curses faqat o'zgargan kataklarni terminalga yuboradi. O'lchangan: 30 / 60 / 120 FPS aniq ushlanadi; 120 da CPU butun kompyuterning ~0.4%. Cheklovsiz rejimda dastur ~990 FPS chiqargan, lekin terminal ekranni monitor chastotasidan (120 Hz) tez chizmaydi — shuning uchun yuqori chegara 240.

### 17a. Terminalda katakdan kichik harakatni qanday ko'rsatasiz?
Katak — eng kichik "piksel". Shuning uchun oraliq holatlar belgilar bilan beriladi: nur chegarasi katakni qisman qoplasa `░` / `▒` (`render.c: ray_coverage`), mayda pufakcha katak ichida `.` → `·` → `˙` bo'lib ko'tariladi, o't `(` `|` `)` holatlari bilan tebranadi. Yuqori FPS'da bu silliq ko'rinadi.

### 17b. Baliq chuqurligi va to'lqinlar nimani ko'rsatadi?
Chuqurlik — jarayonning RSS'i, logarifmik shkalada: `k = (log RSS − log lo) / (log hi − log lo)`, 0 — tepa, 1 — tub (`fish.c: fish_depth_fraction`). `lo`/`hi` — ekrandagi eng kichik va eng katta baliq (`aquarium.c: update_depth_range`), shuning uchun baliqlar butun balandlikka taqsimlanadi. Logarifm kerak, chunki RSS 5 MB dan 2 GB gacha (400 barobar) farq qiladi — chiziqli shkalada bitta katta jarayon hammani tepaga siqib qo'yardi. Chap chetdagi chizg'ich xuddi shu formula bilan chiziladi. To'lqin kuchi — butun tizim CPU'si (50% da eng kuchli, `target_storm`), ~1 s da silliq o'zgaradi.

### 17c. To'da, ota-bola chiziqlari va tarix grafigi qanday ishlaydi?
- **To'da** (`aquarium.c: steer_shoals`, `shoal_leader`): har baliqning yetakchisi — ekrandagi otasi (PPID), ota bo'lmasa — aka-ukalari ichida eng kattasi. Ikki qoida: (1) yetakchidan `4 + 0.6 × n` katakdan uzoqlashayotgan bo'lsa — orqaga buriladi; (2) yetakchi yonida, lekin teskari suzayotgan bo'lsa — yetakchi tomonga buriladi. To'dadan uzoqda qolgan baliq yetib olguncha 3 barobar tez suzadi. Yangi bolalar ota yoniga suzib keladi (`aim_at_parent`). Murakkab "boids" algoritmi emas — ikki qoida. Sinov: `baliq_tugish 5` oilasi ~8 s da 84 ustunlik tarqoqlikdan 3–13 ustunlik to'daga yig'ildi.
- **Chiziqlar** (`render.c: draw_family_links`): tanlangan jarayonning PPID'iga teng PID'li baliq — ota (sariq), PPID'i tanlangan PID'ga teng baliqlar — bolalar (moviy). Panelda "Bolalar: N ta (ekranda M)" — N snapshot'dagi hamma jarayonlardan sanaladi. Windows'da konsolli jarayonning bolalari orasida `conhost` ham chiqadi — bu haqiqiy bola jarayon.
- **Tarix** (`fish.c: push_history`): har snapshot'da baliqqa RSS va CPU% qo'shiladi, 28 tadan oshsa eng eskisi chiqariladi (`memmove`). Grafik 8 darajali `▁..█` belgilar: RAM o'z min..max oralig'ida, CPU 0..max (kamida 10%).

### 18. Signal handler'da nima qilinadi va nega shuncha oz?
Faqat `volatile sig_atomic_t` bayroq o'rnatiladi. Handler istalgan joyda (masalan `malloc` ichida) chaqirilishi mumkin, shuning uchun unda faqat async-signal-safe ishlar qilish mumkin. Chiqish asosiy siklda bayroqni ko'rib, `endwin()` bilan toza bajariladi.

### 19. Kod qanday qilib ikki platformada ishlaydi?
`proc.h` — platformadan mustaqil interfeys. Uning ikki realizatsiyasi bor: `proc_linux.c` va `proc_windows.c`. Makefile OS'ni aniqlab kerakli faylni yig'adi. Umumiy kodda (`main`, `aquarium`, `render`, `ui`) bitta ham `#ifdef _WIN32` yo'q.

### 20. Nega Windows'da PDCurses, ncurses emas?
O'lchadik: MSYS2'dagi MinGW ncurses haqiqiy konsolda faqat 8 rang beradi. PDCurses 3.9 (wincon) `WIDE=Y UTF8=Y` bilan yig'ildi — Windows Terminal'da 256 juft rang va Unicode. Loyihaga faqat tayyor `.a` va `curses.h` qo'shilgan (PROGRESS.md, 6-qaror).

### 21. Monoton soat nima uchun kerak?
Tizim soati (`time()`) foydalanuvchi yoki NTP o'zgartirsa orqaga sakrashi mumkin — animatsiya buziladi. `CLOCK_MONOTONIC` / `QueryPerformanceCounter` faqat oldinga yuradi.

### 22. Thread'lar soni nima beradi va u qayerdan olinadi?
Linux: `/proc/PID/stat` 20-maydon (`num_threads`); Windows: `PROCESSENTRY32.cntThreads`. Ma'lumot panelida ko'rsatiladi. Akvariumning o'zida 2+ thread bor (asosiy + snapshot).

### 23. Akvarium o'zi jarayon yarata oladimi? ("ikra", `n` tugmasi)
Ha. `n` bosilganda menyu ochiladi (`ui.c: open_spawn_menu`): platformaga mos tayyor demolar (`proc_demo_list` — `tools/` yo'li dastur faylining papkasidan: Windows `GetModuleFileName`, Linux `/proc/self/exe`) va oxirgi band — buyruqni qo'lda yozish. Tanlangan buyruq `ui.c: spawn_command` ga beriladi. **Linux** (`proc_linux.c: proc_spawn`): `fork()` akvariumning nusxasini yaratadi; bola ichida stdin/stdout/stderr `dup2()` bilan `/dev/null` ga yo'naltiriladi (terminalni akvarium chizmoqda), keyin `execvp()` bola "tanasini" yangi dasturga almashtiradi — PID o'zgarmaydi. `exec` bajarilmasa bola `_exit(127)` bilan chiqadi (shell'lardagi kabi). **Windows**: `CreateProcess()` yaratish va yuklashni bitta chaqiruvda qiladi; konsol dasturi `CREATE_NO_WINDOW` bilan yashirin ishlaydi. Yangi baliqning otasi — akvarium, shuning uchun u akvarium yoniga suzib keladi va nuqtali chiziq bilan bog'lanadi. Bola tugagach `ui.c: show_child_result` «Natija» oynasini chiqaradi: ishlagan vaqti (ikra paytida `remember_child` vaqtni yozib qo'yadi), qaytish kodining ma'nosi (`describe_exit`: 0 — muvaffaqiyat, 127 — exec xatosi, signal raqami) va demo izohi (`proc_demo_t.note`). Ishlab turganida `ui.c: update_running` har kadrda «Ishlamoqda» oynasini to'ldiradi: `proc_demo_t.seconds` (kutilgan vaqt) dan qolgan soniya va progress, `proc_demo_t.doing` — hozir nima bo'lyapti. Windows 11 da `notepad.exe` faqat ishga tushiruvchi: haqiqiy Bloknotni yaratib, 0.2 s da chiqadi — Bloknot otasiz qoladi (yetim, orphan); Linux'da yetimni `init` (PID 1) oladi, Windows'da esa jarayon shunchaki otasiz ishlayveradi.

### 24. Tugagan bolani kim "yig'ib oladi"? Nega bu muhim?
Ota. `ui.c: reap_children` har kadrda `proc_reap` ni chaqiradi: Linux'da `waitpid(-1, &status, WNOHANG)` — bloklanmaydi, tugagan bola bo'lsa uning qaytish kodini (`WEXITSTATUS`) yoki o'ldirgan signalni (`WTERMSIG`) oladi va kernel jadvalidan o'chiradi. Ota `wait` qilmasa, bola **zombi** bo'lib qoladi (`tools/zombi` aynan shuni ko'rsatadi). Windows'da `WaitForSingleObject(h, 0)` + `GetExitCodeProcess`, keyin `CloseHandle` — handle yopilmaguncha kernel jarayon yozuvini saqlab turadi (Windows'dagi "zombi"ga eng yaqin narsa). Natija jurnalga: `wait: PING (PID 18428) tugadi, qaytish kodi 0`.

### 25. Rejalashtiruvchi (scheduler) nima qiladi? Prioritetni qanday o'zgartirasiz?
Rejalashtiruvchi — kernel'ning qaysi thread qachon va qancha CPU olishini hal qiluvchi qismi. `[`/`]` tanlangan jarayon prioritetini o'zgartiradi (`ui.c: change_priority` → `proc_set_priority`). **Linux**: `setpriority(PRIO_PROCESS, pid, nice)`; nice -20 (eng yuqori) .. 19 (eng past). CFS rejalashtiruvchisi CPU vaqtini nice'ga bog'liq "og'irlik" bo'yicha taqsimlaydi. Joriy nice `/proc/PID/stat` ning 19-maydonidan o'qiladi. **Windows**: `SetPriorityClass` (IDLE, BELOW_NORMAL, NORMAL, ABOVE_NORMAL, HIGH); `GetPriorityClass` bilan o'qiladi. REALTIME ataylab ishlatilmaydi — u tizim thread'larini ham bo'g'ib qo'yishi mumkin. Akvariumda 5 pog'onali umumiy shkala (`PRIO_MIN..PRIO_MAX`), baliq yorlig'ida `⇈ ↑ ↓ ⇊`.

### 26. Prioritet ta'sirini qanday isbotlaysiz? (`tools/poyga`)
Bo'sh 16 yadroli kompyuterda prioritetning ta'siri ko'rinmaydi — CPU hammaga yetadi. Shuning uchun `tools/poyga.c` N ta jarayonni **bitta yadroga bog'laydi** (CPU affinity: Linux `sched_setaffinity`, Windows `SetProcessAffinityMask`; bolalar otaning affinity'sini meros oladi) va ular to'xtovsiz hisoblaydi. O'lchov (Windows, 3 ta poygachi): teng prioritetda **34% / 32% / 31%**; bittasi HIGH qilinganda **99% / 0% / 1%**; IDLE qilinganda **1% / 45% / 49%**. Akvariumda baliq tezligi CPU% ga bog'liq, shuning uchun bu ko'z bilan ko'rinadi.

### 27. Nega Linux'da prioritetni oshirib bo'lmaydi, Windows'da bo'ladi?
Linux'da oddiy foydalanuvchi nice'ni faqat **oshira** (prioritetni pasaytira) oladi; kamaytirish uchun `CAP_SYS_NICE` (root) kerak — aks holda bitta foydalanuvchi butun tizimni egallab olardi. `setpriority` `EACCES`/`EPERM` qaytaradi, akvarium buni `Ruxsat yo'q: prioritet ...` deb jurnalga yozadi va yiqilmaydi. Windows o'z jarayonlariga HIGH gacha ruxsat beradi; faqat REALTIME uchun maxsus huquq kerak (bo'lmasa jimgina HIGH qilinadi).

### 28. Page fault nima? Akvariumda u qanday ko'rinadi?
Jarayon virtual manzilga murojaat qiladi, lekin u sahifa hozir fizik xotirada yo'q — protsessor (MMU) kernel'ga uzilish beradi, kernel sahifani topib (yangi nol sahifa, fayl kesh yoki disk/swap) jadvalga yozadi va jarayon davom etadi. Bu — **page fault**. Linux'da ikki xil: `minflt` (kichik — sahifa xotirada bor, faqat jadvalga ulanadi) va `majflt` (katta — diskdan o'qiladi, sekin); ular `/proc/PID/stat` ning 10- va 12-maydonlari. Windows'da `GetProcessMemoryInfo` → `PageFaultCount` (ikkalasi birga). Ikki snapshot orasidagi farq / soniya = `faults_per_sec` (`compute_rates`). 100/s dan ko'p bo'lsa baliq og'zidan sariq pufak chiqadi, soni logarifmik (`aquarium.c: spawn_fault_bubbles`). Panelda `Page fault: N / s`, `--list` da `PF/s` ustuni.

### 29. Virtual xotira va RSS farqi? Demand paging nima?
**Virtual** — jarayonga ajratilgan manzillar maydoni (Linux `vsize` — VSZ; Windows'da `PagefileUsage` — commit, ya'ni ajratib olingan private xotira). **RSS / Working Set** — shundan hozir fizik RAM'da turgan qismi. Ular farq qiladi, chunki OS sahifani faqat birinchi marta murojaat qilinganda beradi (**demand paging**): `malloc`/`mmap` darhol RAM olmaydi. `tools/baliq_tugish.c: churn_pages` buni ko'rsatadi: har 0.5 s da `mmap` (Windows `VirtualAlloc`) bilan 4 MB oladi — RSS o'zgarmaydi; `memset` bilan yozganda har 4 KB sahifada page fault bo'ladi (4 MB / 4 KB × 2 = ~2000 / s — o'lchovda `2028`), keyin `munmap` (`VirtualFree`) bilan qaytaradi. Malloc emas, chunki u xotirani qayta ishlatib, page fault bermasligi mumkin.
