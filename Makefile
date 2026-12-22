# Math Workbook - build
#
#   make            desktop build with the headless simulator (build/host/mathbook)
#   make test       unit tests + content check + simulator screenshots
#   make check      validate the course files in content/
#   make kobo       cross-compile for Kobo (needs zig, see docs/building.md)
#   make package    build/kobo/mathbook/ folder ready to copy to the device
#   make clean

CC      ?= cc
ZIG     ?= zig
CFLAGS  ?= -O2 -g
WARN    := -std=c11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers
COMMON_SRC := $(wildcard src/core/*.c src/gfx/*.c src/ui/*.c src/ink/*.c src/content/*.c src/learn/*.c src/recog/*.c)
APP_SRC    := $(wildcard src/app/*.c) src/platform/session.c

HOST_BIN   := build/host/mathbook
TEST_BIN   := build/host/tests

FBINK_DIR  := third_party/FBInk
KOBO_TARGET := arm-linux-musleabihf
KOBO_CFLAGS := -target $(KOBO_TARGET) -mcpu=cortex_a7 -O2 -static
KOBO_BIN   := build/kobo/mathbook-bin
FBINK_OBJ  := build/kobo/fbink.o
FBINK_DEFS := -DFBINK_FOR_KOBO -DFBINK_MINIMAL -DFBINK_WITH_DRAW -DFBINK_WITH_IMAGE -DFBINK_VERSION='"vendored"'

.PHONY: all test check kobo package clean screenshots preview

all: $(HOST_BIN)

$(HOST_BIN): $(COMMON_SRC) $(APP_SRC) src/platform/sim/sim.c $(wildcard src/*/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) -DMB_SIM -o $@ $(COMMON_SRC) $(APP_SRC) src/platform/sim/sim.c -lm

$(TEST_BIN): $(COMMON_SRC) tests/test_main.c $(wildcard src/*/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) -o $@ $(COMMON_SRC) tests/test_main.c -lm

check: $(HOST_BIN)
	$(HOST_BIN) --check content/courses

test: $(TEST_BIN) $(HOST_BIN)
	$(TEST_BIN)
	$(HOST_BIN) --check content/courses
	./tests/run_sim.sh $(HOST_BIN)

preview: $(HOST_BIN)
	@mkdir -p build/root && ln -sfn ../../assets/fonts build/root/fonts && ln -sfn ../../content/courses build/root/content && ln -sfn ../../models build/root/models
	$(HOST_BIN) --root build/root --data build/preview-data --preview build/preview

screenshots: $(HOST_BIN)
	./tests/run_sim.sh $(HOST_BIN) build/shots
	@echo "README images (docs/screenshots) are downscaled copies of build/shots/01-home.png, 08-ink.png and a preview figure."

$(FBINK_OBJ): $(FBINK_DIR)/fbink.c
	@test -f $(FBINK_DIR)/stb/stb_image.h || (echo "Run: git submodule update --init --recursive (see docs/building.md)"; exit 1)
	@mkdir -p $(dir $@)
	$(ZIG) cc $(KOBO_CFLAGS) -std=gnu11 -D_GNU_SOURCE $(FBINK_DEFS) -Ithird_party/fbink-shim -I$(FBINK_DIR) -w -c $< -o $@

build/kobo/cutef8.o: $(FBINK_DIR)/cutef8/utf8.c
	$(ZIG) cc $(KOBO_CFLAGS) -std=gnu11 -D_GNU_SOURCE -w -c $< -o $@

build/kobo/dfa.o: $(FBINK_DIR)/cutef8/dfa.c
	$(ZIG) cc $(KOBO_CFLAGS) -std=gnu11 -D_GNU_SOURCE -w -c $< -o $@

build/kobo/qimagescale.o: $(FBINK_DIR)/qimagescale/qimagescale.c
	$(ZIG) cc $(KOBO_CFLAGS) -std=gnu11 -D_GNU_SOURCE $(FBINK_DEFS) -I$(FBINK_DIR) -w -c $< -o $@

kobo: $(KOBO_BIN)

$(KOBO_BIN): $(COMMON_SRC) $(APP_SRC) src/platform/kobo/kobo.c $(FBINK_OBJ) build/kobo/cutef8.o build/kobo/dfa.o build/kobo/qimagescale.o
	$(ZIG) cc $(KOBO_CFLAGS) $(WARN) -I$(FBINK_DIR) -o $@ $(COMMON_SRC) $(APP_SRC) src/platform/kobo/kobo.c $(FBINK_OBJ) build/kobo/cutef8.o build/kobo/dfa.o build/kobo/qimagescale.o -lm

package: $(KOBO_BIN) check
	rm -rf build/kobo/mathbook
	mkdir -p build/kobo/mathbook/fonts
	cp $(KOBO_BIN) build/kobo/mathbook/mathbook-bin
	cp kobo/mathbook.sh build/kobo/mathbook/
	cp assets/fonts/*.ttf assets/fonts/LICENSES.md build/kobo/mathbook/fonts/
	cp -r content/courses build/kobo/mathbook/content
	mkdir -p build/kobo/mathbook/models
	cp models/*.seq models/lexicon-*.txt models/LICENSES.md build/kobo/mathbook/models/
	cp LICENSE build/kobo/mathbook/
	@echo "Package ready in build/kobo/mathbook (see docs/installing.md)"

clean:
	rm -rf build
