# Makefile — «Akvarium» loyihasini yig'ish.
# OS avtomatik aniqlanadi:
#   Windows (MSYS2 MinGW64) -> proc_windows.c
#   Linux   (WSL Ubuntu)    -> proc_linux.c
#
# Maqsadlar: make, make tools, make run, make list, make clean, make install

CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -O2 -pthread -MMD -MP
LDFLAGS = -pthread

# Ikkala platforma uchun umumiy fayllar
COMMON_SRC = src/main.c src/aquarium.c src/fish.c src/render.c src/ui.c src/eventlog.c src/snapshot.c

ifeq ($(OS),Windows_NT)
    # ---- Windows ----
    EXE        = .exe
    PROC_SRC   = src/proc_windows.c
    # psapi — GetProcessMemoryInfo, winmm — timeBeginPeriod (aniq Sleep)
    PROC_LIBS  = -lpsapi -lwinmm
    # -static: libwinpthread-1.dll exe ichiga kiradi — MSYS2'siz terminaldan ham ishlaydi
    LDFLAGS   += -static
    # PDCurses o'zimiz yig'gan (third_party/pdcurses/README.md): Unicode + UTF-8
    # PDC_NCMOUSE — getmouse() ncurses bilan bir xil ko'rinishda (sichqoncha kodi bitta)
    CFLAGS    += -Ithird_party/pdcurses/include -DPDC_WIDE -DPDC_FORCE_UTF8 -DPDC_NCMOUSE
    CURSES_LIB = third_party/pdcurses/lib/libpdcurses.a
    TOOLS      = tools/baliq_tugish$(EXE) tools/poyga$(EXE)
else
    # ---- Linux ----
    EXE        =
    # NCURSES_WIDECHAR — ncurses'ning Unicode (keng belgi) funksiyalarini yoqadi
    CFLAGS    += -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200809L -DNCURSES_WIDECHAR=1
    PROC_SRC   = src/proc_linux.c
    PROC_LIBS  =
    CURSES_LIB = -lncursesw
    TOOLS      = tools/baliq_tugish tools/poyga tools/zombi
endif

LDLIBS = $(CURSES_LIB) $(PROC_LIBS) -lm

TARGET = akvarium$(EXE)
SRC    = $(COMMON_SRC) $(PROC_SRC)
OBJ    = $(patsubst src/%.c,build/%.o,$(SRC))
DEP    = $(OBJ:.o=.d)

.PHONY: all tools run list clean install

all: $(TARGET)

# Asosiy dasturni bog'lash (link)
$(TARGET): $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

# Har bir .c fayl build/ papkasida .o ga kompilyatsiya qilinadi
build/%.o: src/%.c | build
	$(CC) $(CFLAGS) -c -o $@ $<

build:
	mkdir -p build

# Demo vositalar (har biri bitta .c fayldan)
tools: $(TOOLS)

tools/%$(EXE): tools/%.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<

run: $(TARGET)
	./$(TARGET)

list: $(TARGET)
	./$(TARGET) --list

clean:
	rm -rf build $(TARGET) $(TOOLS) tools/*.d

# Ixtiyoriy, faqat Linux uchun
install: $(TARGET)
	install -m 755 $(TARGET) /usr/local/bin/

# Sarlavha fayllar o'zgarsa kerakli .o qayta yig'iladi (-MMD yaratgan .d fayllar)
-include $(DEP)
