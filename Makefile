# InkApp - build
#
# core/        the shared library: util, gfx, ui, ink, recog, platform (kobo, sim, session)
# apps/math/   Math Workbook, built on the core
#
#   make            desktop build of Math Workbook with the headless simulator (build/host/mathbook)
#   make core       the core alone, as a static library (build/host/libinkapp-core.a)
#   make test       unit tests + content check + simulator tour + session replay
#   make check      validate the course files in apps/math/content/
#   make kobo       cross-compile for Kobo (needs zig, see docs/building.md)
#   make package    build/kobo/mathbook/ folder ready to copy to the device
#   make clean

CC      ?= cc
ZIG     ?= zig
CFLAGS  ?= -O2 -g
WARN    := -std=c11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers

CORE        := core/src
MATH        := apps/math
CORE_SRC    := $(wildcard $(CORE)/util/*.c $(CORE)/gfx/*.c $(CORE)/ui/*.c $(CORE)/ink/*.c $(CORE)/recog/*.c)
CORE_HDR    := $(wildcard $(CORE)/*/*.h $(CORE)/*.h)
MATH_LIB    := $(MATH)/src/expr/expr.c $(wildcard $(MATH)/src/content/*.c $(MATH)/src/learn/*.c)
MATH_HDR    := $(wildcard $(MATH)/src/*/*.h)
# Sources in the order the single-command builds compile them.
COMMON_SRC  := $(MATH)/src/expr/expr.c $(wildcard $(CORE)/util/*.c $(CORE)/gfx/*.c $(CORE)/ui/*.c $(CORE)/ink/*.c) \
               $(wildcard $(MATH)/src/content/*.c $(MATH)/src/learn/*.c $(CORE)/recog/*.c)
APP_SRC     := $(wildcard $(MATH)/src/app/*.c) $(CORE)/platform/session.c $(CORE)/platform/job.c
INC         := -I$(CORE)
FONTS       := core/assets/fonts
MODELS      := core/models
CONTENT     := $(MATH)/content/courses

HOST_BIN   := build/host/mathbook
TEST_BIN   := build/host/tests

FBINK_DIR  := third_party/FBInk
KOBO_TARGET := arm-linux-musleabihf
KOBO_CFLAGS := -target $(KOBO_TARGET) -mcpu=cortex_a7 -O2 -static
KOBO_BIN   := build/kobo/mathbook-bin
FBINK_OBJ  := build/kobo/fbink.o
FBINK_DEFS := -DFBINK_FOR_KOBO -DFBINK_MINIMAL -DFBINK_WITH_DRAW -DFBINK_WITH_IMAGE -DFBINK_VERSION='"vendored"'

.PHONY: all core test check kobo package clean screenshots preview check-boundaries

all: $(HOST_BIN)

$(HOST_BIN): $(COMMON_SRC) $(APP_SRC) $(CORE)/platform/sim/sim.c $(CORE_HDR) $(MATH_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) $(INC) -DMB_SIM -o $@ $(COMMON_SRC) $(APP_SRC) $(CORE)/platform/sim/sim.c -lm

$(TEST_BIN): $(COMMON_SRC) tests/test_main.c $(CORE)/platform/job.c $(CORE_HDR) $(MATH_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) $(INC) -o $@ $(COMMON_SRC) $(CORE)/platform/job.c tests/test_main.c -lm

# The core compiles on its own: it never includes an app.
CORE_LIB   := build/host/libinkapp-core.a
CORE_OBJ   := $(patsubst $(CORE)/%.c,build/host/core/%.o,$(CORE_SRC) $(CORE)/platform/session.c $(CORE)/platform/job.c)
core: $(CORE_LIB) check-boundaries
$(CORE_LIB): $(CORE_OBJ)
	ar rcs $@ $^
build/host/core/%.o: $(CORE)/%.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) -c $< -o $@
check-boundaries:
	@! grep -rn -E '#include "[^"]*(apps/|content/|learn/|expr/|app/)' $(CORE) || { echo "core must not include app code"; exit 1; }

check: $(HOST_BIN)
	$(HOST_BIN) --check $(CONTENT)

test: $(TEST_BIN) $(HOST_BIN) core
	$(TEST_BIN)
	$(HOST_BIN) --check $(CONTENT)
	./tests/run_sim.sh $(HOST_BIN)

preview: $(HOST_BIN)
	@mkdir -p build/root && ln -sfn ../../$(FONTS) build/root/fonts && ln -sfn ../../$(CONTENT) build/root/content && ln -sfn ../../$(MODELS) build/root/models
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

$(KOBO_BIN): $(COMMON_SRC) $(APP_SRC) $(CORE)/platform/kobo/kobo.c $(FBINK_OBJ) build/kobo/cutef8.o build/kobo/dfa.o build/kobo/qimagescale.o
	$(ZIG) cc $(KOBO_CFLAGS) $(WARN) $(INC) -I$(FBINK_DIR) -o $@ $(COMMON_SRC) $(APP_SRC) $(CORE)/platform/kobo/kobo.c $(FBINK_OBJ) build/kobo/cutef8.o build/kobo/dfa.o build/kobo/qimagescale.o -lm

package: $(KOBO_BIN) check
	rm -rf build/kobo/mathbook
	mkdir -p build/kobo/mathbook/fonts
	cp $(KOBO_BIN) build/kobo/mathbook/mathbook-bin
	cp $(MATH)/packaging/mathbook.sh build/kobo/mathbook/
	cp $(FONTS)/*.ttf $(FONTS)/LICENSES.md build/kobo/mathbook/fonts/
	cp -r $(CONTENT) build/kobo/mathbook/content
	mkdir -p build/kobo/mathbook/models
	cp $(MODELS)/*.seq $(MODELS)/lexicon-*.txt $(MODELS)/LICENSES.md build/kobo/mathbook/models/
	cp LICENSE build/kobo/mathbook/
	@echo "Package ready in build/kobo/mathbook (see docs/installing.md)"

clean:
	rm -rf build
