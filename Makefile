# TraceX Viewer
#   make            holt beim ersten Mal raylib 5.5 (GitHub), baut es statisch, dann tracex_viewer und gen_trx
#   make beispiel   erzeugt beispiel.trx zum Ausprobieren
#   make RAYLIB_DIR=/pfad/zu/raylib/src   eigenes raylib verwenden (muss libraylib.a enthalten)
#
# raylib wird statisch gelinkt, weil der Viewer sich vor raylibs GLFW-Maus-Callback haengt
# (macOS-Trackpad-Taps). Homebrew-raylib versteckt die GLFW-Funktionen und reicht dafuer nicht.

CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -std=c99 -D_DEFAULT_SOURCE
# raylib ist statisch gelinkt: GLFW-Funktionen fuer den Trackpad-Klick-Fix sind erreichbar
VIEWER_DEFS := -DTRX_GLFW_HOOK=1
UNAME   := $(shell uname -s)

RAYLIB_VERSION := 5.5
ifdef RAYLIB_DIR
  RAYLIB_SRC :=
  RAYLIB_LIB := $(RAYLIB_DIR)/libraylib.a
  RL_CFLAGS  := -I$(RAYLIB_DIR)
else
  RAYLIB_SRC := third_party/raylib-$(RAYLIB_VERSION)
  RAYLIB_LIB := $(RAYLIB_SRC)/src/libraylib.a
  RL_CFLAGS  := -I$(RAYLIB_SRC)/src
endif

ifeq ($(UNAME),Darwin)
  SYS_LIBS := -framework OpenGL -framework Cocoa -framework IOKit -framework CoreVideo -framework CoreAudio -framework AudioToolbox
else
  SYS_LIBS := -lGL -lm -lpthread -ldl -lrt -lX11
endif

all: tracex_viewer gen_trx

$(RAYLIB_SRC)/src/libraylib.a:
	@mkdir -p third_party
	@test -d $(RAYLIB_SRC) || git clone --depth 1 --branch $(RAYLIB_VERSION) https://github.com/raysan5/raylib.git $(RAYLIB_SRC)
	$(MAKE) -C $(RAYLIB_SRC)/src PLATFORM=PLATFORM_DESKTOP RAYLIB_LIBTYPE=STATIC

tracex_viewer: src/main.c src/trx.c src/trx.h src/fonts_embedded.h $(RAYLIB_LIB)
	$(CC) $(CFLAGS) $(VIEWER_DEFS) $(RL_CFLAGS) -o $@ src/main.c src/trx.c $(RAYLIB_LIB) $(SYS_LIBS) -lm

gen_trx: tools/gen_trx.c
	$(CC) $(CFLAGS) -o $@ tools/gen_trx.c

beispiel: gen_trx
	./gen_trx -o beispiel.trx

clean:
	rm -f tracex_viewer gen_trx beispiel.trx

distclean: clean
	rm -rf third_party

.PHONY: all beispiel clean distclean
