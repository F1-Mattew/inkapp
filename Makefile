# InkApp - build
#
# core/        the shared library: util, gfx, ui, ink, recog, platform (kobo, sim, session)
# apps/math/   Math Lab, built on the core
#
#   make            desktop build of Math Lab with the headless simulator (build/host/mathlab)
#   make core       the core alone, as a static library (build/host/libinkapp-core.a)
#   make test       unit tests + content check + simulator tour + session replay
#   make check      validate the course files in apps/math/content/
#   make kobo       cross-compile for Kobo (needs zig, see docs/building.md)
#   make package    build/kobo/mathlab/ folder ready to copy to the device
#   make clean

CC      ?= cc
ZIG     ?= zig
CFLAGS  ?= -O2 -g
WARN    := -std=c11 -D_GNU_SOURCE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers

CORE        := core/src
MATH        := apps/math
CORE_SRC    := $(wildcard $(CORE)/util/*.c $(CORE)/gfx/*.c $(CORE)/ui/*.c $(CORE)/ink/*.c $(CORE)/recog/*.c)
CORE_HDR    := $(wildcard $(CORE)/*/*.h $(CORE)/*.h)
MATH_HDR    := $(wildcard $(MATH)/src/*/*.h)
# Sources in the order the single-command builds compile them.
COMMON_SRC  := $(MATH)/src/expr/expr.c $(wildcard $(CORE)/util/*.c $(CORE)/gfx/*.c $(CORE)/ui/*.c $(CORE)/ink/*.c) \
               $(wildcard $(MATH)/src/content/*.c $(MATH)/src/learn/*.c $(MATH)/src/lab/*.c $(CORE)/recog/*.c)
APP_SRC     := $(wildcard $(MATH)/src/app/*.c) $(CORE)/platform/session.c $(CORE)/platform/job.c $(CORE)/platform/screen.c $(CORE)/platform/trace.c
INC         := -I$(CORE)
FONTS       := core/assets/fonts
MODELS      := core/models
CONTENT     := $(MATH)/content/courses
FIXTURES    := tests/fixtures/courses

HOST_BIN   := build/host/mathlab
TEST_BIN   := build/host/tests

# Apps other than Math Lab link only the core (no recogniser).
UI_CORE_SRC := $(wildcard $(CORE)/util/*.c $(CORE)/gfx/*.c $(CORE)/ui/*.c) \
               $(CORE)/platform/session.c $(CORE)/platform/job.c $(CORE)/platform/screen.c $(CORE)/platform/trace.c
CHESS       := apps/chess
CHESS_SRC   := $(CHESS)/src/chess.c $(CHESS)/src/engine.c
CHESS_BIN   := build/host/chess
ENGINE_TEST := build/host/engine_test

FBINK_DIR  := third_party/FBInk
KOBO_TARGET := arm-linux-musleabihf
KOBO_CFLAGS := -target $(KOBO_TARGET) -mcpu=cortex_a7 -O2 -static
KOBO_BIN   := build/kobo/mathlab-bin
FBINK_OBJ  := build/kobo/fbink.o
FBINK_DEFS := -DFBINK_FOR_KOBO -DFBINK_MINIMAL -DFBINK_WITH_DRAW -DFBINK_WITH_IMAGE -DFBINK_VERSION='"vendored"'

.PHONY: all core test test-unit test-content test-sim test-engine test-apps test-trace check kobo package clean screenshots preview check-boundaries ml-compare read-lines chess launcher sync test-sync kobo-apps package-apps traced

all: $(HOST_BIN)

$(HOST_BIN): $(COMMON_SRC) $(APP_SRC) $(CORE)/platform/sim/sim.c $(CORE_HDR) $(MATH_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) $(INC) -DMB_SIM -o $@ $(COMMON_SRC) $(APP_SRC) $(CORE)/platform/sim/sim.c -lm

$(TEST_BIN): $(COMMON_SRC) tests/test_main.c $(CORE)/platform/job.c $(CORE_HDR) $(MATH_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) $(INC) -o $@ $(COMMON_SRC) $(CORE)/platform/job.c tests/test_main.c -lm

# The core compiles on its own: it never includes an app.
CORE_LIB   := build/host/libinkapp-core.a
CORE_OBJ   := $(patsubst $(CORE)/%.c,build/host/core/%.o,$(CORE_SRC) $(CORE)/platform/session.c $(CORE)/platform/job.c $(CORE)/platform/screen.c $(CORE)/platform/trace.c)
core: $(CORE_LIB) check-boundaries
$(CORE_LIB): $(CORE_OBJ)
	ar rcs $@ $^
build/host/core/%.o: $(CORE)/%.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) -c $< -o $@
# Chess (apps/chess): the engine is compact, search-heavy C; one warning is off
CHESS_WARN := $(WARN) -Wno-unused-but-set-variable
chess: $(CHESS_BIN) $(ENGINE_TEST)
$(CHESS_BIN): $(UI_CORE_SRC) $(CHESS_SRC) $(CORE)/platform/sim/sim.c $(CORE_HDR) $(CHESS)/src/engine.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(CHESS_WARN) $(INC) -I$(CHESS)/src -DMB_SIM -o $@ $(UI_CORE_SRC) $(CHESS_SRC) $(CORE)/platform/sim/sim.c -lm
$(ENGINE_TEST): $(CHESS)/tests/engine_test.c $(CHESS)/src/engine.c $(CHESS)/src/engine.h
	@mkdir -p $(dir $@)
	$(CC) -O2 $(CHESS_WARN) -o $@ $(CHESS)/tests/engine_test.c $(CHESS)/src/engine.c

# Launcher (apps/launcher): the app list shown by inkapp.sh
LAUNCHER     := apps/launcher
LAUNCHER_BIN := build/host/launcher
launcher: $(LAUNCHER_BIN)
$(LAUNCHER_BIN): $(UI_CORE_SRC) $(LAUNCHER)/src/launcher.c $(CORE)/platform/sim/sim.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) $(INC) -DMB_SIM -o $@ $(UI_CORE_SRC) $(LAUNCHER)/src/launcher.c $(CORE)/platform/sim/sim.c -lm

# Sync (apps/sync): the screen in C, the network half in Go (it needs HTTPS)
GO        ?= go
SYNC      := apps/sync
SYNC_BIN  := build/host/sync
SYNC_GO   := $(wildcard $(SYNC)/helper/*.go) $(SYNC)/helper/go.mod
# written into the package; only a release (vX.Y.Z) updates itself
VERSION   ?= $(shell git describe --tags --always --dirty 2>/dev/null || echo unknown)
sync: $(SYNC_BIN)
$(SYNC_BIN): $(UI_CORE_SRC) $(SYNC)/src/sync.c $(CORE)/platform/sim/sim.c $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) $(INC) -DMB_SIM -o $@ $(UI_CORE_SRC) $(SYNC)/src/sync.c $(CORE)/platform/sim/sim.c -lm
build/kobo/inkapp-sync: $(SYNC_GO)
	@mkdir -p $(dir $@)
	cd $(SYNC)/helper && CGO_ENABLED=0 GOOS=linux GOARCH=arm GOARM=7 $(GO) build -trimpath -ldflags="-s -w" -o $(CURDIR)/$@ .

check-boundaries:
	@! grep -rn -E '#include "[^"]*(apps/|content/|learn/|lab/|expr/|app/)' $(CORE) || { echo "core must not include app code"; exit 1; }

check: $(HOST_BIN)
	$(HOST_BIN) --check $(CONTENT)

# Independent parts: `make -j test` runs them side by side.
test: core test-unit test-content test-sim test-engine test-apps test-trace test-sync
test-unit: $(TEST_BIN)
	$(TEST_BIN)
test-content: $(HOST_BIN)
	$(HOST_BIN) --check $(CONTENT)
	$(HOST_BIN) --check $(FIXTURES)
	./tests/run_notions.sh
	./tests/run_package.sh
test-sim: $(HOST_BIN)
	./tests/run_sim.sh $(HOST_BIN)
test-engine: $(ENGINE_TEST)
	$(ENGINE_TEST)
test-apps: chess launcher
	./tests/run_apps.sh
test-sync: sync
	cd $(SYNC)/helper && $(GO) vet . && $(GO) test .
	./tests/run_sync.sh
test-trace: chess launcher traced $(HOST_BIN)
	./tests/run_trace.sh

# inkapp-traced: the system watcher that runs beside the apps (core/src/platform/kobo/traced.c)
TRACED_SRC := $(CORE)/platform/kobo/traced.c $(CORE)/platform/trace.c $(CORE)/util/util.c $(CORE)/util/utf8.c
traced: build/host/inkapp-traced
build/host/inkapp-traced: $(TRACED_SRC) $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(WARN) $(INC) -o $@ $(TRACED_SRC) -lm
build/kobo/inkapp-traced: $(TRACED_SRC) $(CORE_HDR)
	@mkdir -p $(dir $@)
	$(ZIG) cc $(KOBO_CFLAGS) $(WARN) $(INC) -o $@ $(TRACED_SRC) -lm

preview: $(HOST_BIN)
	@mkdir -p build/root && ln -sfn ../../$(FONTS) build/root/fonts && ln -sfn ../../$(CONTENT) build/root/content && ln -sfn ../../$(MODELS) build/root/models
	$(HOST_BIN) --root build/root --data build/preview-data --preview build/preview

screenshots: $(HOST_BIN)
	./tests/run_sim.sh $(HOST_BIN) build/shots
	@echo "README images (docs/screenshots) are downscaled copies: 08-ink.png for ink.png, a lab card of the real courses for lab.png."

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

# Optional ExecuTorch backend for the line recogniser (docs/executorch.md):
#   make package ML=executorch ET_BUILD=<runtime build> ET_SRC=<executorch checkout> PTE_DIR=<.pte folder>
# The runtime comes from tools/executorch/build-runtime.sh, the programs from
# tools/executorch/convert_seq.py. Without ML=executorch nothing changes.
ML ?= c
ifeq ($(ML),executorch)
ifeq ($(ET_BUILD),)
$(error ML=executorch needs ET_BUILD=<folder made by tools/executorch/build-runtime.sh>)
endif
ET_SRC  ?= ../executorch
PTE_DIR ?= build/pte
ET_OBJ  := build/kobo/seq_et.o build/kobo/line_et.o build/kobo/cpuinfo_musl.o
ET_LIBS := -Wl,--whole-archive $(ET_BUILD)/backends/xnnpack/libxnnpack_backend.a $(ET_BUILD)/libexecutorch_selected_kernels.a \
	$(ET_BUILD)/libexecutorch.a -Wl,--no-whole-archive \
	$(ET_BUILD)/backends/xnnpack/libxnnpack_profiler.a \
	$(ET_BUILD)/extension/module/libextension_module_static.a $(ET_BUILD)/extension/data_loader/libextension_data_loader.a \
	$(ET_BUILD)/extension/flat_tensor/libextension_flat_tensor.a $(ET_BUILD)/extension/named_data_map/libextension_named_data_map.a \
	$(ET_BUILD)/extension/tensor/libextension_tensor.a $(ET_BUILD)/extension/threadpool/libextension_threadpool.a \
	$(ET_BUILD)/kernels/portable/libportable_kernels.a $(ET_BUILD)/kernels/portable/cpu/util/libkernels_util_all_deps.a \
	$(ET_BUILD)/libexecutorch_core.a \
	$(ET_BUILD)/backends/xnnpack/third-party/XNNPACK/libXNNPACK.a $(ET_BUILD)/backends/xnnpack/third-party/XNNPACK/libxnnpack-microkernels-prod.a \
	$(ET_BUILD)/backends/xnnpack/third-party/pthreadpool/libpthreadpool.a $(ET_BUILD)/backends/xnnpack/third-party/cpuinfo/libcpuinfo.a \
	$(ET_BUILD)/third-party/flatcc/lib/libflatccrt.a -lpthread
KOBO_ML_DEFS := -DINKAPP_EXECUTORCH
KOBO_LINK    := $(ZIG) c++
build/kobo/%_et.o: $(CORE)/ml/%_et.cpp $(CORE)/ml/%_et.h
	@mkdir -p $(dir $@)
	$(ZIG) c++ $(KOBO_CFLAGS) -Os -std=c++17 -DNDEBUG -DC10_USING_CUSTOM_GENERATED_MACROS \
		-I$(ET_SRC)/.. -I$(ET_SRC)/runtime/core/portable_type/c10 -I$(ET_BUILD) -c $< -o $@

# cpuinfo built against musl does not read the CPU features: see the file
build/kobo/cpuinfo_musl.o: $(CORE)/ml/cpuinfo_musl.c
	@mkdir -p $(dir $@)
	$(ZIG) cc $(KOBO_CFLAGS) $(WARN) -c $< -o $@

# tests/ml_compare.c on the Kobo (or qemu-arm): both backends must agree
ml-compare: build/kobo/ml-compare
build/kobo/ml-compare: tests/ml_compare.c $(CORE)/recog/seq.c $(CORE)/recog/ctc.c $(CORE)/util/util.c $(CORE)/util/utf8.c $(ET_OBJ)
	@mkdir -p build/kobo/ml-objs
	cd build/kobo/ml-objs && $(ZIG) cc $(KOBO_CFLAGS) $(WARN) $(KOBO_ML_DEFS) -I$(CURDIR)/$(CORE) -c $(addprefix $(CURDIR)/,$(filter %.c,$^))
	$(KOBO_LINK) $(KOBO_CFLAGS) -o $@ build/kobo/ml-objs/*.o $(ET_OBJ) $(ET_LIBS) -lm

# tests/read_lines.c: the whole reading of text, to try under qemu-arm or on the Kobo
READ_LINES_SRC := tests/read_lines.c $(wildcard $(CORE)/recog/*.c) $(CORE)/util/util.c $(CORE)/util/utf8.c
read-lines: build/kobo/read-lines
build/kobo/read-lines: $(READ_LINES_SRC) $(CORE_HDR) $(ET_OBJ)
	@mkdir -p build/kobo/rl-objs
	cd build/kobo/rl-objs && $(ZIG) cc $(KOBO_CFLAGS) -std=c11 $(WARN) $(KOBO_ML_DEFS) -I$(CURDIR)/$(CORE) -c $(addprefix $(CURDIR)/,$(READ_LINES_SRC))
	$(KOBO_LINK) $(KOBO_CFLAGS) -o $@ build/kobo/rl-objs/*.o $(ET_OBJ) $(ET_LIBS) -lm
else
KOBO_LINK := $(ZIG) cc
endif

KOBO_OBJS := $(FBINK_OBJ) build/kobo/cutef8.o build/kobo/dfa.o build/kobo/qimagescale.o
$(KOBO_BIN): $(COMMON_SRC) $(APP_SRC) $(CORE)/platform/kobo/kobo.c $(KOBO_OBJS) $(ET_OBJ) build/kobo/.ml-$(ML)
ifeq ($(ML),executorch)
	@mkdir -p build/kobo/c-objs
	cd build/kobo/c-objs && $(ZIG) cc $(KOBO_CFLAGS) -std=c11 $(WARN) $(KOBO_ML_DEFS) $(addprefix -I$(CURDIR)/,$(patsubst -I%,%,$(INC)) $(FBINK_DIR)) -c $(addprefix $(CURDIR)/,$(COMMON_SRC) $(APP_SRC) $(CORE)/platform/kobo/kobo.c)
	$(KOBO_LINK) $(KOBO_CFLAGS) -o $@ build/kobo/c-objs/*.o $(KOBO_OBJS) $(ET_OBJ) $(ET_LIBS) -lm
else
	$(ZIG) cc $(KOBO_CFLAGS) $(WARN) $(INC) -I$(FBINK_DIR) -o $@ $(COMMON_SRC) $(APP_SRC) $(CORE)/platform/kobo/kobo.c $(KOBO_OBJS) -lm
endif

# Chess and the launcher for the Kobo, packaged together in build/kobo/inkapp
# (docs/installing.md): inkapp.sh, launcher-bin, apps.txt, version.txt, fonts/, chess/, sync/.
KOBO_UI_SRC := $(UI_CORE_SRC) $(CORE)/platform/kobo/kobo.c
build/kobo/chess-bin: $(KOBO_UI_SRC) $(CHESS_SRC) $(KOBO_OBJS)
	$(ZIG) cc $(KOBO_CFLAGS) $(CHESS_WARN) $(INC) -I$(CHESS)/src -I$(FBINK_DIR) -o $@ $(KOBO_UI_SRC) $(CHESS_SRC) $(KOBO_OBJS) -lm
build/kobo/launcher-bin: $(KOBO_UI_SRC) $(LAUNCHER)/src/launcher.c $(KOBO_OBJS)
	$(ZIG) cc $(KOBO_CFLAGS) $(WARN) $(INC) -I$(FBINK_DIR) -o $@ $(KOBO_UI_SRC) $(LAUNCHER)/src/launcher.c $(KOBO_OBJS) -lm
build/kobo/sync-bin: $(KOBO_UI_SRC) $(SYNC)/src/sync.c $(KOBO_OBJS)
	$(ZIG) cc $(KOBO_CFLAGS) $(WARN) $(INC) -I$(FBINK_DIR) -o $@ $(KOBO_UI_SRC) $(SYNC)/src/sync.c $(KOBO_OBJS) -lm
kobo-apps: build/kobo/chess-bin build/kobo/launcher-bin build/kobo/sync-bin build/kobo/inkapp-sync build/kobo/inkapp-traced
package-apps: kobo-apps
	rm -rf build/kobo/inkapp
	mkdir -p build/kobo/inkapp/fonts build/kobo/inkapp/chess build/kobo/inkapp/sync
	cp build/kobo/launcher-bin build/kobo/inkapp-traced $(LAUNCHER)/packaging/inkapp.sh $(LAUNCHER)/packaging/apps.txt build/kobo/inkapp/
	cp $(FONTS)/*.ttf $(FONTS)/LICENSES.md build/kobo/inkapp/fonts/
	cp build/kobo/chess-bin $(CHESS)/packaging/chess.sh build/kobo/inkapp/chess/
	cp build/kobo/sync-bin build/kobo/inkapp-sync $(SYNC)/packaging/sync.sh $(SYNC)/packaging/trial.sh build/kobo/inkapp/sync/
	echo "$(VERSION)" > build/kobo/inkapp/version.txt
	cp LICENSE build/kobo/inkapp/
	@echo "Package ready in build/kobo/inkapp (see docs/installing.md)"

# rebuild the binary when ML changes
build/kobo/.ml-$(ML):
	@mkdir -p build/kobo && rm -f build/kobo/.ml-* && touch $@

package: $(KOBO_BIN) build/kobo/inkapp-traced check $(if $(filter executorch,$(ML)),build/kobo/ml-compare)
	rm -rf build/kobo/mathlab
	mkdir -p build/kobo/mathlab/fonts
	cp $(KOBO_BIN) build/kobo/mathlab/mathlab-bin
	cp build/kobo/inkapp-traced build/kobo/mathlab/
	cp $(MATH)/packaging/mathlab.sh build/kobo/mathlab/
	cp $(FONTS)/*.ttf $(FONTS)/LICENSES.md build/kobo/mathlab/fonts/
	cp -r $(CONTENT) build/kobo/mathlab/content
	mkdir -p build/kobo/mathlab/models
	cp $(MODELS)/*.seq $(MODELS)/lexicon-*.txt $(MODELS)/LICENSES.md build/kobo/mathlab/models/
ifeq ($(ML),executorch)
	cp $(PTE_DIR)/*.pte $(wildcard $(PTE_DIR)/LICENSES-*.txt) build/kobo/mathlab/models/
	cp build/kobo/ml-compare tools/executorch/ml-compare.sh build/kobo/mathlab/
endif
	cp LICENSE build/kobo/mathlab/
	@echo "Package ready in build/kobo/mathlab (see docs/installing.md)"

clean:
	rm -rf build
