# Harvest Moon: Back to Nature for PC (64-bit). Build from an MSYS2 MINGW64 shell: make -j8
#
# src/gen is the game's code, recompiled from the console executable by
# tools/recomp.py (make gen); src/port is the machine it runs on.
CC    = gcc
B     = build
EXE   = hmbtn.exe
PY   ?= python

# MSYS make passes no TMP to its recipes; native gcc then tries C:\Windows
$(shell mkdir -p $(B)/tmp)
export TMP  := $(shell cygpath -m "$(CURDIR)/$(B)/tmp")
export TEMP := $(TMP)

SDL_CFLAGS :=$(shell sdl2-config --cflags | sed 's/-Dmain=SDL_main//')
SDL_LIBS   := $(shell sdl2-config --libs | sed 's/-lSDL2main//;s/-mwindows//') -lcomdlg32

CFLAGS_GEN  := -std=gnu11 -O2 -g0 -fwrapv -fno-strict-aliasing -w -Isrc/port
CFLAGS_PORT := -DSDL_MAIN_HANDLED -std=gnu11 -O2 -g -Wall -Wno-unused-function -fwrapv -fno-strict-aliasing -Isrc/port -Isrc/gen $(SDL_CFLAGS)
ifdef TRACE
CFLAGS_GEN  += -DREC_TRACE
CFLAGS_PORT += -DREC_TRACE
endif

GEN_SRCS  := $(wildcard src/gen/*.c)
PORT_SRCS := $(wildcard src/port/*.c)
OBJS := $(patsubst src/%.c,$(B)/%.o,$(GEN_SRCS) $(PORT_SRCS))

all: $(EXE)

RES := $(if $(wildcard src/port/hmbtn.ico),$(B)/hmbtn_res.o)
$(EXE): $(OBJS) $(RES)
	$(CC) -o $@ $^ $(SDL_LIBS) -mwindows -lm -static-libgcc

$(B)/gen/%.o: src/gen/%.c src/port/recomp_rt.h src/gen/rec_funcs.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_GEN) -c $< -o $@

$(B)/port/%.o: src/port/%.c $(wildcard src/port/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS_PORT) -c $< -o $@

# the picture's inner loops
$(B)/port/gpu.o: CFLAGS_PORT += -O3 -msse4.1

$(B)/hmbtn_res.o: src/port/hmbtn.rc src/port/hmbtn.ico
	@mkdir -p $(dir $@)
	windres -I src/port $< -o $@

# regenerate the recompiled code (after changing tools/ or the HLE_FN list)
gen:
	$(PY) tools/recomp.py game re/symbols.tsv src/port src/gen

clean:
	rm -rf $(B) $(EXE)

.PHONY: all gen clean

# our trees, crops, finds and fish -> assets/ (they are grown by these programs; nothing of the game is needed)
art:
	@mkdir -p assets/trees
	$(PY) tools/apple_tree.py assets/trees
	$(PY) tools/world_trees.py assets/trees round town maple cherry bush hedge fir conifer spruce bamboo vine
	$(PY) tools/crops.py
	$(PY) tools/wild.py
	$(PY) tools/catch.py
	$(PY) tools/leap.py
.PHONY: art

# what the installer packs (installer/harvest-moon.iss): the program without its debugging names
release: $(EXE)
	@mkdir -p $(B)/release
	strip -o $(B)/release/$(EXE) $(EXE)
	cp SDL2.dll $(B)/release/
.PHONY: release
