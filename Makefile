# TraceX Viewer
#   make            fetches raylib 5.5 (GitHub) the first time, builds it statically, then tracex_viewer and gen_trx
#   make example    writes example.trx to try things out
#   make RAYLIB_DIR=/path/to/raylib/src   use your own raylib (must contain libraylib.a)
#
# raylib is linked statically because the viewer hooks in front of raylib's GLFW mouse callback
# (macOS trackpad taps). Homebrew's raylib hides the GLFW functions and is not enough for that.

CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -std=c99 -D_DEFAULT_SOURCE
# raylib is linked statically: the GLFW functions for the trackpad click fix are reachable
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

example: gen_trx
	./gen_trx -o example.trx

clean:
	rm -f tracex_viewer gen_trx example.trx

distclean: clean
	rm -rf third_party

.PHONY: all example clean distclean
