# PDCurses (Windows uchun yig'ilgan)

Bu papkada faqat yig'ilgan kutubxona va uning sarlavha fayli bor. Manba kodi loyihaga qo'shilmagan.

| Fayl | Nima |
|---|---|
| `include/curses.h` | PDCurses sarlavhasi |
| `lib/libpdcurses.a` | wincon porti, statik kutubxona (Unicode: `WIDE=Y UTF8=Y`) |

- **Manba:** https://github.com/wmcbrine/PDCurses, commit `e9af89a7e7fc69d5b194b5432df57eefb6d83505` (PDCurses 3.9, `PDC_BUILD 3908`).
- **Litsenziya:** PDCurses'ning asosiy qismi va wincon porti public domain hisoblanadi.
- **Nega PDCurses:** MSYS2 repozitoriyasida PDCurses paketi yo'q. MinGW ncurses esa haqiqiy Windows konsolida doim 8 rangli drayverga o'tadi. PDCurses 3.9 Windows Terminal'ni (`WT_SESSION`) aniqlaydi va unda 256 rang beradi. O'lchangan qiymatlar: `COLORS=768, COLOR_PAIRS=256`.

## Qanday yig'ilgan («MSYS2 MINGW64» terminalida)

```bash
git clone https://github.com/wmcbrine/PDCurses.git
cd PDCurses
git checkout e9af89a7e7fc69d5b194b5432df57eefb6d83505
cd wincon
make WIDE=Y UTF8=Y
# natija: wincon/pdcurses.a
cp pdcurses.a  <loyiha>/third_party/pdcurses/lib/libpdcurses.a
cp ../curses.h <loyiha>/third_party/pdcurses/include/curses.h
```

Loyiha Makefile'i bu kutubxonani `-DPDC_WIDE -DPDC_FORCE_UTF8` bayroqlari bilan ulaydi. Bu bayroqlar kutubxona yig'ilgandagi `WIDE=Y UTF8=Y` sozlamalariga mos keladi.
