# 🐠 Akvarium — jarayonlarni jonli akvarium sifatida ko'rsatuvchi monitor

Kompyuterdagi har bir jarayon terminalda suzib yurgan baliqqa aylanadi. Baliqning kattaligi RAM'ni, tezligi CPU'ni, rangi esa jarayonlar oilasini bildiradi (C11, ncurses / PDCurses).

## Talaba ma'lumotlari

| | |
|---|---|
| **F.I.Sh** | Safarboyev Sarvar Rashid o'g'li |
| **Guruh** | SRM002-2 |
| **Fan** | Operatsion tizimlar |
| **O'qituvchi** | Bekimmetova Durdona |
| **Topshiriq** | 4-topshiriq: «Erkin mavzu (C tili)» |
| **Mavzu** | Akvarium: jarayonlarni jonli akvarium sifatida ko'rsatuvchi monitor |

## Qisqa tavsif

`ps`, `top` yoki Task Manager jarayonlarni quruq jadval qilib ko'rsatadi. **Akvarium** esa ularni ko'rinadigan va esda qoladigan qiladi:

- har bir jarayon bitta baliq, uning **PID**'i va nomi baliq ustida yozilgan;
- **RAM (RSS)** qancha katta bo'lsa, baliq ham shuncha katta bo'ladi (mayda baliqdan kitgacha);
- **CPU** qancha ko'p ishlatilsa, baliq shuncha tez suzadi;
- bitta **oiladagi** jarayonlar (masalan, brauzer va uning bolalari) bir xil rangda bo'ladi;
- yangi jarayon (`fork`/`exec`) paydo bo'lsa, akvariumga yangi baliq suzib kiradi; jarayon tugasa, baliq ag'darilib yuzaga qalqib chiqadi;
- **zombi** jarayon skelet-baliq bo'lib ko'rinadi, **to'xtatilgan** (`SIGSTOP`) jarayon esa muzlagan baliq bo'lib qoladi;
- baliqni tanlab, jarayonni tugatish (`kill`), muzlatish (`SIGSTOP`) va qayta jonlantirish (`SIGCONT`) mumkin.

Maqsad: jarayon, PID/PPID, jarayonlar daraxti, holatlar, xotira, CPU vaqti, signallar, zombi va thread'lar kabi OS tushunchalarini jonli ko'rsatish.

## Skrinshot

![akvarium](docs/screenshot.png)

> Rasmni talaba o'zi oladi va `docs/screenshot.png` ga qo'yadi.

## O'rnatish

### Windows (MSYS2 MinGW64) — asosiy demo platformasi

1. MSYS2'ni o'rnating: https://www.msys2.org (yoki `winget install -e --id MSYS2.MSYS2`).
2. **«MSYS2 MINGW64»** terminalida:
   ```bash
   pacman -Syu
   pacman -S --needed mingw-w64-x86_64-gcc make
   ```
3. Loyihani yig'ing:
   ```bash
   cd /c/Users/<user>/Desktop/os-a4-safarboyev
   make          # akvarium.exe
   make tools    # tools/baliq_tugish.exe, tools/poyga.exe
   ```

**PDCurses haqida.** MSYS2 repozitoriyasida PDCurses paketi yo'q. MSYS2'dagi MinGW ncurses esa haqiqiy Windows konsolida faqat 8 rang beradi. Shuning uchun PDCurses 3.9 manba kodidan yig'ilgan va loyihaga **faqat tayyor kutubxona** sifatida qo'shilgan: `third_party/pdcurses/lib/libpdcurses.a` + `include/curses.h`. Qayta yig'ish kerak bo'lsa, «MSYS2 MINGW64» terminalida:

```bash
git clone https://github.com/wmcbrine/PDCurses.git
cd PDCurses && git checkout e9af89a7e7fc69d5b194b5432df57eefb6d83505
cd wincon && make WIDE=Y UTF8=Y          # Unicode + UTF-8
cp pdcurses.a  <loyiha>/third_party/pdcurses/lib/libpdcurses.a
cp ../curses.h <loyiha>/third_party/pdcurses/include/curses.h
```

Batafsil: [third_party/pdcurses/README.md](third_party/pdcurses/README.md). Windows Terminal'da o'lchangan qiymatlar: `COLORS=768`, `COLOR_PAIRS=256`.

> Dasturni **Windows Terminal**'da ishga tushiring. 256 rang va Unicode faqat shu terminalda bo'ladi; eski konsol oynasida 8 rangli soddalashtirilgan palitra ishlaydi. `akvarium.exe` statik yig'ilgan, shuning uchun uni oddiy PowerShell'dan ham ishga tushirish mumkin.

### Linux (Ubuntu / WSL 2)

```bash
sudo apt install build-essential libncursesw5-dev
make
make tools    # tools/baliq_tugish, tools/poyga, tools/zombi
```

WSL'da loyiha papkasiga `/mnt/c/Users/<user>/Desktop/os-a4-safarboyev` orqali kiriladi.

## Ishga tushirish va argumentlar

```
./akvarium [-i SONIYA] [-n MAX_BALIQ] [-u] [--fps N] [--list] [--no-intro] [--ascii] [--help]
  -i 1.0      yangilanish oralig'i (0.2..10)
  -n 60       ekrandagi baliqlar chegarasi (1..500)
  -u          faqat o'z jarayonlarim
  --fps 120   kadrlar soni / soniya (10..240)
  --list      akvariumsiz: jarayonlarni jadval qilib chiqaradi (ps ga o'xshash)
  --no-intro  boshlang'ich introni o'tkazib yuborish
  --ascii     Unicode o'rniga oddiy ASCII belgilar
  --help      yordam
```

Makefile maqsadlari: `make`, `make tools`, `make run`, `make list` (`./akvarium --list`), `make clean`, `make install` (Linux, `/usr/local/bin`).

`--list` rejimi akvariumsiz, ma'lumot qayerdan kelayotganini tekshirish uchun. CPU% to'g'ri chiqishi uchun 0.5 s oraliqda ikkita snapshot olinadi:

```
    PID    PPID HOLAT   RSS(MB)  VIRT(MB)   CPU%     PF/s  PRI   THR  NOM
   9208   15320     S       4.0       0.6    0.0        0   +0     2  baliq_tugish
  18520    9208     R     203.6     200.9   24.7     2028   +0     2  baliq_tugish
```

`VIRT` — virtual xotira (Linux: VSZ, Windows: commit), `PF/s` — soniyadagi page fault'lar, `PRI` — prioritet darajasi (-2 .. +2).

## Boshqaruv tugmalari

| Tugma | Amal |
|---|---|
| `←` `→` / `Tab` | Keyingi/oldingi baliqni tanlash (chapdan o'ngga) |
| Sichqoncha | Baliqni bosib tanlash |
| `Enter` | Ma'lumot panelini ochish/yopish |
| `k` | Jarayonni tugatish (tasdiq so'raladi: `[y/n]`) |
| `s` | Muzlatish (`SIGSTOP` / `SuspendThread`) |
| `c` | Davom ettirish (`SIGCONT` / `ResumeThread`) |
| `n` | **Ikra menyusi:** tayyor demolar (poyga, baliq oilasi, ping/sleep, bloknot-yetim jarayon/zombi, xato buyruq) yoki o'z buyrug'ingizni yozib, yangi jarayon yaratish. Bola tugagach **«Natija» oynasi**: qancha ishladi, qaytish kodi nimani bildiradi, demo nimani ko'rsatdi ; ishlab turganida yuqori o'ng burchakda **«Ishlamoqda» oynasi** — taymer (`qoldi 52 s`), progress chizig'i va hozir nima bo'layotgani (12 s dan keyin o'zi yopiladi, `Esc` — darhol) (`fork` + `execvp` / `CreateProcess`). Akvarium ota bo'ladi, tugagach `wait` bilan qaytish kodi jurnalga yoziladi |
| `[` / `]` | **Prioritet:** tanlangan jarayon prioritetini pasaytirish / oshirish (Linux `setpriority` — nice, Windows `SetPriorityClass`). Baliq yorlig'ida `⇈ ↑ ↓ ⇊` belgisi |
| `u` | Faqat o'z jarayonlarim / hammasi |
| `K` | Kernel jarayonlarini ko'rsatish/yashirish |
| `o` | Saralash: RSS ↔ CPU |
| `/` | Nom bo'yicha filtr (bo'sh qatorda Enter — filtrni olib tashlash) |
| `+` / `-` | Animatsiya tezligi |
| `p` | Pauza |
| `h` | Yordam oynasi (o'lchangan FPS ham shu yerda) |
| `q`, `Ctrl+C` | Chiqish (terminal to'liq tiklanadi) |

**Xavfsizlik:** PID 0 va 1, akvariumning o'zi va uning otasi (terminal) uchun `k`/`s` rad etiladi, sababi jurnalga yoziladi. Boshqa foydalanuvchi jarayoni bo'lsa, `Ruxsat yo'q: ...` xabari chiqadi va dastur yiqilmaydi. Dastur administrator huquqini so'ramaydi.

## Belgilar ma'nosi

| Ko'rinish | Ma'nosi |
|---|---|
| `»°▶` | mayda baliq: RSS < 10 MB |
| `><(((°▶` | kichik baliq: 10–100 MB |
| `><((((((°▶` | o'rta baliq: 100–500 MB |
| 3 qatorli `▄▀█` kit | ≥ 500 MB |
| Tez suzish | CPU yuklamasi yuqori (tezlik = v_min + CPU% × (v_max − v_min)) |
| Rang | oila: oila boshi PID'idan hash → 6 rangdan biri |
| Yorqin / xira | oldingi / orqa qatlam (chuqurlik, PID'dan aniqlanadi) |
| Ko'k-oq rang + `*` | muzlatilgan jarayon (`SIGSTOP`, holat `T`) |
| `»┼┼┼°▶` kulrang skelet | zombi (holat `Z`): qumga cho'kib yotadi |
| **Chuqurlik** | RAM (logarifmik): eng kichik baliq tepada, eng katta tubda. Chap chetdagi chizg'ich (`├ 50 MB`, `├ 100 MB` ...) ekrandagi baliqlarga moslashadi |
| **To'da** | bola jarayonlar otasiga ergashib, to'da bo'lib bir tomonga birga suzadi (ota ekranda bo'lmasa — aka-ukalar birga). `fork()` qilingan bolalar to'g'ridan-to'g'ri ota yoniga suzib keladi |
| Nuqtali chiziqlar `· · ·` | tanlangan baliqdan: **sariq** — otasiga (PPID), **moviy** — bolalariga |
| Ma'lumot panelidagi `▁▃▅█` | so'nggi ~28 s dagi RAM va CPU tarixi (xotira sizishi — o'suvchi zinapoya) |
| **To'lqinlar** | butun tizim CPU yuklamasi: tinch → mayda to'lqin; yuklansa → tez va ko'pikli (`≈`) |
| **Yashil maydon** + miltillovchi baliq + `★ nom` | yangi jarayon (`fork`/`exec`): 5 s davomida, kichik bo'lsa ham ko'rsatiladi |
| **Qizil maydon** + ag'darilgan baliq (ko'zi `x`) + `× nom` | jarayon tugadi: yuzaga qalqib chiqib yo'qolguncha |
| **Sariq pufakchalar** baliq og'zidan | page fault: jarayon xotirada yo'q sahifaga murojaat qildi (≥ 100 ta/s; qancha ko'p bo'lsa, shuncha tez-tez) |
| `⇈ ↑ ↓ ⇊` yorliq oxirida | prioritet: eng yuqori, yuqori, past, eng past (oddiyda belgi yo'q) |
| Jurnal: `+` / `−` / `↯` / `!` | yangi / tugadi / signal yuborildi / xato |

## Arxitektura

```
                ┌──────────────────────────────────────────────┐
                │  main.c — argumentlar, 30 FPS asosiy sikl    │
                └──────┬───────────────┬───────────────┬───────┘
                       │               │               │
              ┌────────▼──────┐ ┌──────▼──────┐ ┌──────▼──────┐
              │  aquarium.c   │ │  render.c   │ │    ui.c     │
              │  fish.c       │ │  (curses)   │ │  tugmalar   │
              │  eventlog.c   │ └─────────────┘ └─────────────┘
              └────────▲──────┘
                       │ snapshot (mutex + ikki bufer)
              ┌────────┴──────┐
              │  snapshot.c   │  ← alohida pthread oqimi
              └────────┬──────┘
                       │ proc.h (platformadan mustaqil interfeys)
          ┌────────────┴────────────┐
   ┌──────▼───────┐          ┌──────▼────────┐
   │ proc_linux.c │          │proc_windows.c │
   │   /proc      │          │  Windows API  │
   └──────────────┘          └───────────────┘
```

| Fayl | Vazifasi |
|---|---|
| `src/main.c` | Argumentlar, `--list` rejimi, curses'ni ishga tushirish, 30 FPS sikl, signal handler |
| `src/config.h` | Sozlamalar struct'i va barcha nomlangan konstantalar |
| `src/proc.h` | Platformadan mustaqil jarayon interfeysi |
| `src/proc_linux.c` | `/proc` orqali: ro'yxat, holat, RSS, CPU, egasi; `kill()` signallari |
| `src/proc_windows.c` | ToolHelp32, `GetProcessMemoryInfo`, `GetProcessTimes`, token SID; `TerminateProcess`, `Suspend/ResumeThread` |
| `src/snapshot.c` | Snapshot'ni alohida `pthread` oqimida olish, mutex bilan himoyalangan almashinuv |
| `src/aquarium.c` | Snapshot ↔ baliqlar sinxronlash, oila boshi, filtr/saralash, pufakchalar, o'tlar, qum |
| `src/fish.c` | Bitta baliq: sprite'lar, ko'zgu/ag'darish, harakat fizikasi (lerp, burilish, sinusoida) |
| `src/render.c` | Chizish: 256/8 rang palitrasi, suv gradienti, nurlar, baliqlar, yorliqlar, panellar, intro |
| `src/ui.c` | Tugmalar, sichqoncha, tanlash, tasdiq oynalari, xavfsizlik qoidalari, filtr |
| `src/eventlog.c` | Hodisalar jurnali — halqa bufer |
| `tools/baliq_tugish.c` | Demo: N ta bola jarayon (Linux `fork`, Windows `CreateProcess`) |
| `tools/poyga.c` | Demo: N ta jarayon bitta yadroga bog'lanib CPU uchun poyga qiladi (rejalashtiruvchi va prioritet) |
| `tools/zombi.c` | Demo (Linux): zombi jarayon |

Umumiy qatlam platformani bilmaydi: unda bitta ham `#ifdef _WIN32` yo'q. Platformaga xos hamma kod `proc_linux.c` / `proc_windows.c` ichida.

## Qaysi OS tushunchalari ishlatilgan

| Tushuncha | Kodda qayerda |
|---|---|
| Jarayon, PID, PPID | `proc.h` (`proc_info_t`), `proc_linux.c: read_stat_file`, `proc_windows.c: add_process` |
| Jarayonlar daraxti, oila | `aquarium.c: family_head`, `is_root` (PPID zanjiri bo'ylab yuqoriga) |
| Jarayon holatlari (R, S, T, Z) | `proc_linux.c: state_from_char`, `fish.c` (muz, skelet), `render.c: state_name` |
| `/proc` virtual fayl tizimi | `proc_linux.c`: `/proc/PID/stat`, `comm`, `statm`, `/proc/stat`, `/proc/meminfo` |
| Rezident xotira (RSS / Working Set) | `proc_linux.c: read_extra_files`, `proc_windows.c: read_process_details` |
| Virtual xotira va page fault'lar (demand paging) | `proc_linux.c: read_stat_file` (`minflt`, `majflt`, `vsize`), `proc_windows.c: read_process_details` (`PageFaultCount`, `PagefileUsage`), `compute_rates`, `aquarium.c: spawn_fault_bubbles`, `tools/baliq_tugish.c: churn_pages` (`mmap`/`munmap`, `VirtualAlloc`/`VirtualFree`) |
| CPU vaqti va CPU% | `compute_cpu_percent` (ikkala platformada): ikki snapshot orasidagi farq |
| Signallar: SIGTERM, SIGKILL, SIGSTOP, SIGCONT | `proc_linux.c: send_signal`, `proc_kill`, `proc_force_kill`, `proc_suspend`, `proc_resume` |
| Foydalanuvchi va huquqlar (UID / SID, EPERM) | `proc_linux.c` (`st_uid == getuid()`), `proc_windows.c: read_token_user`, `ui.c: log_result` |
| `fork()`, `exec()`, `waitpid()`, `CreateProcess()` | `proc_linux.c: proc_spawn, proc_reap`, `proc_windows.c: proc_spawn, proc_reap`, `ui.c: spawn_command, reap_children` (ikra), `tools/baliq_tugish.c` |
| Zombi jarayon | `tools/zombi.c`, `fish.c` (skelet sprite) |
| Thread'lar va sinxronizatsiya (mutex, double buffer) | `snapshot.c` (`sampler_main`, `sampler_poll`), `proc_windows.c` (`stopped_lock`) |
| Signal handler | `main.c: on_quit_signal` (faqat bayroq o'rnatadi) |
| Monoton soat, uyqu | `proc_monotonic_time`, `proc_sleep` (`clock_gettime`/`nanosleep`, `QueryPerformanceCounter`/`Sleep`) |
| Rejalashtiruvchi va prioritet (nice, prioritet sinfi), CPU affinity | `proc_linux.c: proc_set_priority, level_from_nice`, `proc_windows.c: proc_set_priority, level_from_class`, `ui.c: change_priority`, `tools/poyga.c` (`sched_setaffinity` / `SetProcessAffinityMask`) |

## Linux va Windows solishtiruvi

| Mavzu | Linux | Windows |
|---|---|---|
| Jarayonlar ro'yxati | `/proc` ichidagi raqamli papkalar (`opendir`) | `CreateToolhelp32Snapshot` + `Process32First/Next` |
| Xotira | `/proc/PID/statm` (RSS sahifalarda) | `GetProcessMemoryInfo` → `WorkingSetSize` |
| Virtual xotira, page fault | `/proc/PID/stat`: `vsize`, `minflt` + `majflt` (kichik va katta) | `PagefileUsage` (commit), `PageFaultCount` (soft + hard birga) |
| CPU vaqti | `/proc/PID/stat` (utime + stime, tick) | `GetProcessTimes` (kernel + user, 100 ns) |
| Egasi | `/proc/PID` papkasining `st_uid` | Access token → `TokenUser` SID |
| Tugatish | `kill(pid, SIGTERM)`, keyin kerak bo'lsa `SIGKILL` | `TerminateProcess` (darhol, majburiy) |
| Muzlatish | `SIGSTOP` / `SIGCONT` (kernel holati `T`) | Har bir thread uchun `SuspendThread` / `ResumeThread` (holat yo'q, ro'yxatni o'zimiz yuritamiz) |
| Zombi | Bor: ota `wait()` qilmaguncha holat `Z` | Yo'q: «ota kutishi» mexanizmi yo'q |
| Yangi jarayon | `fork()` (nusxa) + `exec()` | `CreateProcess()` (yangi dastur bilan birdan) |
| Bolani kutish | `waitpid()`: qaytish kodi yoki signal raqami; chaqirilmasa bola zombi | `WaitForSingleObject` + `GetExitCodeProcess`; handle `CloseHandle` bilan yopiladi |
| Prioritet | `nice` (-20..19), `setpriority()`; oshirish faqat root'ga | Prioritet sinfi (IDLE..HIGH, REALTIME), `SetPriorityClass()`; o'z jarayoniga oddiy foydalanuvchi ham HIGH bera oladi |
| Ota jarayon tugasa | Bola PID 1 ga (init) o'tadi | PPID eskiligicha qoladi, ota yo'q bo'lib qoladi |
| Curses | ncursesw | PDCurses (wincon) |

## Demo ssenariy (himoya uchun)

1. **Windows Terminal**'da `akvarium.exe` ni oching. Intro chiqadi, keyin baliqlar suzib kiradi. Status qatorida jarayonlar soni, CPU va RAM ko'rinadi.
2. `h` bosing. Yordam oynasida tugmalar va **o'lchangan FPS (≈120)** ko'rinadi. 60 Hz ekranda (proyektor) `--fps 60` bilan ishga tushiring.
3. Brauzer yoki Telegram'ni oching. 1–2 soniyada yangi baliqlar suzib kiradi va jurnalga `+ yangi: ...` yoziladi. Yopilganda baliqlar ag'darilib yuzaga chiqadi (`− tugadi: ...`).
4. `n` bosing — **ikra menyusi** ochiladi — va `2` (Baliq oilasi) ni tanlang. Bitta terminalning o'zida, boshqa oyna kerak emas. Bir xil rangli 5 ta har xil kattalikdagi baliq paydo bo'ladi. CPU'si yuqorilari tezroq suzadi, keyin birin-ketin tugaydi. Shu yerda `fork()` va `CreateProcess()` farqini tushuntiring. Baliqlar og'zidan **sariq pufakchalar** chiqadi: har bola har 0.5 s da 4 MB yangi xotira olib unga yozadi — page fault (demand paging), panelda `Page fault: ~2000 / s`.
5. **Ikra:** `n` → `3` (Windows: Ping, Linux: Sleep). Akvarium o'zi bola jarayon yaratadi: yangi baliq `★` bilan paydo bo'ladi, otasi (akvarium) bilan nuqtali chiziq bog'lanadi. Tugaganda jurnalda `wait: ... qaytish kodi 0` va ekranda «Natija» oynasi: `Ishladi 5.1 s. Qaytish kodi 0 - muvaffaqiyatli tugadi.` Ping'ni `k` bilan o'ldirsangiz — kod 1 va «Siz uni k tugmasi bilan tugatdingiz». `n` → `5` (Ataylab xato — mavjud bo'lmagan dastur): tizim chaqiruvi xato qaytarganda dastur yiqilmasligini ko'rsating. Oxirgi band — o'z buyrug'ingizni yozish.
6. **Rejalashtiruvchi:** `n` → `1` (Poyga). Uchta jarayon bitta yadro uchun poyga qiladi: baliqlar bir xil tezlikda suzadi (har biri ~33% CPU). `/poyga` bilan filtrlab bittasini tanlang va `]` ni ikki marta bosing: uning CPU'si ~99% ga chiqib, baliq uchib ketadi, qolganlari deyarli to'xtaydi (`⇈` belgisi). `[` bilan pasaytirsangiz, aksincha. Linux'da oshirish root talab qiladi (`Ruxsat yo'q` chiqadi), lekin qolganlarini pasaytirish ishlaydi.
7. `/` bilan `baliq` deb filtrlang, `Tab` bilan baliqni tanlang, `Enter` bilan panelni oching (PID, PPID, oila boshi, RAM/CPU progress-barlari, prioritet, virtual xotira, page fault/s).
8. `s` bosing: baliq muzlaydi (`*`). Task Manager'da (yoki Linux'da `ps -o stat`) jarayon to'xtagani ko'rinadi. `c` bosing: davom etadi.
9. `k` → `y` bosing: jarayon tugaydi. Akvariumning o'zini tanlab `k` bosing: **rad etiladi**.
10. **WSL (Linux)**'da: `./akvarium` va boshqa terminalda `./tools/zombi`. Skelet-baliq paydo bo'ladi, 30 s dan keyin yo'qoladi. `ps -o pid,stat,comm` da `Z` holati ko'rinadi.
11. Terminal oynasi o'lchamini o'zgartiring: hammasi qayta joylashadi. `q` bosing: terminal toza tiklanadi.

## Qo'shimcha hujjatlar

- [docs/HIMOYA.md](docs/HIMOYA.md) — himoyaga tayyorgarlik: ehtimoliy savollar va javoblar.
