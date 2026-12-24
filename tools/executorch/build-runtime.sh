#!/bin/sh
# Build the ExecuTorch runtime (XNNPACK backend, weight cache on) as static
# libraries for the Kobo, with the same toolchain as the app: Zig, musl, armv7.
#
#   tools/executorch/build-runtime.sh EXECUTORCH_SRC OUT_DIR MODEL.pte...
#
# EXECUTORCH_SRC  a checkout of pytorch/executorch (tested: 98f16d5), with its
#                 submodules; executorch-musl-assert.patch is applied if needed
# OUT_DIR         build folder; pass it to the app build: make kobo ML=executorch ET_BUILD=OUT_DIR
# MODEL.pte...    the programs made by convert_seq.py (one is enough) and by
#                 convert_line.py (line.pte and one line-*.pte): only the
#                 operators they use are compiled in (selective build)
# Needs: cmake, ninja, Python 3 with PyYAML (ExecuTorch's code generators) and the
# ziglang package (pip install ziglang==0.17.1; set ZIG_PYTHON if it is another Python). About 15 minutes on 4 cores.
set -e
SRC=$(cd "$1" && pwd)
OUT=$(mkdir -p "$2" && cd "$2" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
shift 2
MODEL=
for m in "$@"; do MODEL="$MODEL${MODEL:+;}$(cd "$(dirname "$m")" && pwd)/$(basename "$m")"; done
PY=${PYTHON:-python3}      # runs ExecuTorch's code generators (needs PyYAML)
ZPY=${ZIG_PYTHON:-$PY}     # has the ziglang package

git -C "$SRC" apply --check "$HERE/executorch-musl-assert.patch" 2>/dev/null && git -C "$SRC" apply "$HERE/executorch-musl-assert.patch"

# zig rejects XNNPACK's -march=armv7-a/armv8.2-a: translate them into -mcpu names.
# -fno-sanitize=undefined: zig turns its UB sanitizer on for code built without
# optimisation (cpuinfo, pthreadpool), and a static app has no runtime for it
mkdir -p "$OUT/zig"
for tool in cc c++; do
	cat > "$OUT/zig/zig-$tool" <<WRAP
#!/bin/sh
cpu="-mcpu=cortex_a7"
for a in "\$@"; do
	case "\$a" in
	-march=armv8.2-a*) cpu="-mcpu=cortex_a55+fullfp16+dotprod" ;;
	-march=armv8*) cpu="-mcpu=cortex_a53" ;;
	-march=armv7* | -march=armv6*) cpu="-mcpu=cortex_a7" ;;
	-mfpu=*) ;;
	*) set -- "\$@" "\$a" ;;
	esac
	shift
done
exec $ZPY -m ziglang $tool -target arm-linux-musleabihf -D_GNU_SOURCE -fno-sanitize=undefined \$cpu "\$@"
WRAP
done
printf '#!/bin/sh\nexec %s -m ziglang ar "$@"\n' "$ZPY" > "$OUT/zig/zig-ar"
printf '#!/bin/sh\nexec %s -m ziglang ranlib "$@"\n' "$ZPY" > "$OUT/zig/zig-ranlib"
chmod +x "$OUT"/zig/*

cmake -S "$SRC" -B "$OUT" -G Ninja -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=armv7 \
	-DCMAKE_BUILD_TYPE=MinSizeRel -DPYTHON_EXECUTABLE="$(command -v $PY)" \
	-DCMAKE_C_COMPILER="$OUT/zig/zig-cc" -DCMAKE_CXX_COMPILER="$OUT/zig/zig-c++" \
	-DCMAKE_AR="$OUT/zig/zig-ar" -DCMAKE_RANLIB="$OUT/zig/zig-ranlib" \
	-DCMAKE_C_FLAGS=-DNDEBUG -DCMAKE_CXX_FLAGS=-DNDEBUG \
	-DEXECUTORCH_BUILD_XNNPACK=ON -DEXECUTORCH_BUILD_PORTABLE_OPS=ON -DEXECUTORCH_SELECT_OPS_MODEL="$MODEL" \
	-DEXECUTORCH_BUILD_EXTENSION_MODULE=ON -DEXECUTORCH_BUILD_EXTENSION_DATA_LOADER=ON \
	-DEXECUTORCH_BUILD_EXTENSION_FLAT_TENSOR=ON -DEXECUTORCH_BUILD_EXTENSION_NAMED_DATA_MAP=ON \
	-DEXECUTORCH_BUILD_EXTENSION_TENSOR=ON -DEXECUTORCH_BUILD_EXECUTOR_RUNNER=OFF \
	-DEXECUTORCH_BUILD_TESTS=OFF -DEXECUTORCH_BUILD_DEVTOOLS=OFF -DEXECUTORCH_OPTIMIZE_SIZE=ON \
	-DEXECUTORCH_ENABLE_LOGGING=ON -DEXECUTORCH_LOG_LEVEL=Info \
	-DEXECUTORCH_XNNPACK_ENABLE_WEIGHT_CACHE=ON -DEXECUTORCH_XNNPACK_SHARED_WORKSPACE=ON \
	-DEXECUTORCH_XNNPACK_ENABLE_KLEIDI=OFF -DXNNPACK_ENABLE_ARM_BF16=OFF -DXNNPACK_ENABLE_ARM_DOTPROD=OFF \
	-DXNNPACK_ENABLE_ARM_FP16_SCALAR=OFF -DXNNPACK_ENABLE_ARM_FP16_VECTOR=OFF -DXNNPACK_ENABLE_ARM_I8MM=OFF
cmake --build "$OUT" -j"$(nproc)"
echo "ExecuTorch runtime ready in $OUT"
