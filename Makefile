CC ?= cc
CFLAGS ?= -std=c99 -O1 -Wall -DON_HOST
SRCS = src/util.c src/data.c src/hpc.c src/gfx.c src/world.c src/game.c src/mp.c src/ui.c src/audio.c
HOST = .build/host_test
QEMU_OUT ?= build/qemu-check
PREVIEW_OUT ?= build/qemu-preview

.PHONY: all test shots cartridge qemu qemu-mp preview store-art store clean

all: test

$(HOST): $(SRCS) tools/host_test.c src/on.h
	@mkdir -p .build
	$(CC) $(CFLAGS) $(SRCS) tools/host_test.c -o $@

test: $(HOST)
	$(HOST) model
	$(HOST) smoke
	$(HOST) rivals
	$(HOST) multiplayer
	$(HOST) balance

shots: $(HOST)
	@mkdir -p build/shots
	$(HOST) shots build/shots

cartridge:
	bash scripts/build.sh

qemu: cartridge
	python3 scripts/qemu_run.py --out $(QEMU_OUT) --cities 2 --trace

# two QEMU consoles, teams then versus, through a LOCAL PRG32-Multiplayer-Server
qemu-mp: cartridge
	python3 scripts/qemu_mp.py --out build/qemu-mp

# the full tour to Hamburg on QEMU; the 60 s trailer is made of its real frames
preview: cartridge
	python3 scripts/qemu_run.py --video --out $(PREVIEW_OUT) --cities 13
	@mkdir -p assets/store
	cp $(PREVIEW_OUT)/preview.mp4 assets/store/preview.mp4

# the Store screenshot from the QEMU captures of the tour; the icon is kept, since a
# crop position only fits one run (to redo it: --icon CAPTURE --at X Y)
store-art:
	python3 tools/make_store_art.py $(PREVIEW_OUT) assets/store --screenshot scroll_up --icon none

# packs and validates dist/overclocking-nerds-<version>-store.zip (never publishes)
store: cartridge
	bash scripts/pack-store-bundle.sh

clean:
	rm -rf .build build
