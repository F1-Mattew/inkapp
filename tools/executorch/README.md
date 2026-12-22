# ExecuTorch on 32-bit ARMv7 (Kobo Libra Colour): reproducible test

> **Using it in the app:** see [docs/ml.md](../../docs/ml.md). There, `convert_seq.py` turns the app's own `.seq` models into ExecuTorch programs and checks they compute the same, and `build-runtime.sh` builds the runtime with the app's toolchain. The rest of this page is the research build and benchmarks that came first.

Built on 2026-12-21 from `pytorch/executorch` main @ `98f16d5` (version.txt 1.8.0). Python exporter: `executorch` 1.6.0 from PyPI, torch 2.15.0, Python 3.12.

## Results

| Build | Toolchain | Result |
|---|---|---|
| Runtime + XNNPACK, no portable ops | GCC 13.3 `arm-linux-gnueabihf`, `-mcpu=cortex-a7 -mfpu=neon-vfpv4`, static glibc | **1044/1044 targets, no patch needed** |
| Same | Zig 0.17.1 `arm-linux-musleabihf` (your toolchain) | Fails out of the box, builds after 3 fixes (below) |
| Runtime + XNNPACK + selective portable ops (`EXECUTORCH_SELECT_OPS_MODEL`) | GCC, static glibc | Builds; static C11 test binary **2.14 MB stripped** |
| Runtime + XNNPACK, musl | Zig | Static test binary **1.70 MB stripped** (without portable ops) |

The fixes needed for musl with Zig:

1. `executorch-musl-assert.patch`: c10 declares `__assert_fail` with the glibc signature (`noexcept`, `unsigned int line`). musl's `<assert.h>` disagrees, so every C++ file fails in release builds (`-DNDEBUG`). Three added lines.
2. `zig-cc-wrapper.sh`: `zig cc` rejects XNNPACK's `-march=armv7-a` / `-march=armv8.2-a+dotprod+fp16` ("unknown CPU: armv7"). The wrapper translates these into `-mcpu=` names.
3. `-D_GNU_SOURCE` for C files: XNNPACK's `src/runtime.c` uses `clock_gettime` without a feature macro.

Also pass `-DXNNPACK_ENABLE_ARM_BF16=OFF -DXNNPACK_ENABLE_ARM_DOTPROD=OFF -DXNNPACK_ENABLE_ARM_FP16_SCALAR=OFF -DXNNPACK_ENABLE_ARM_FP16_VECTOR=OFF -DXNNPACK_ENABLE_ARM_I8MM=OFF -DEXECUTORCH_XNNPACK_ENABLE_KLEIDI=OFF`. The Cortex-A53 has none of these extensions.

## Configure line (glibc variant)

```bash
cmake -S executorch -B et-gnu -G Ninja -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=armv7 \
  -DCMAKE_BUILD_TYPE=MinSizeRel -DPYTHON_EXECUTABLE=python3 \
  -DCMAKE_C_COMPILER=arm-linux-gnueabihf-gcc -DCMAKE_CXX_COMPILER=arm-linux-gnueabihf-g++ \
  -DCMAKE_C_FLAGS="-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard" \
  -DCMAKE_CXX_FLAGS="-mcpu=cortex-a7 -mfpu=neon-vfpv4 -mfloat-abi=hard" \
  -DEXECUTORCH_BUILD_XNNPACK=ON -DEXECUTORCH_BUILD_PORTABLE_OPS=ON \
  -DEXECUTORCH_SELECT_OPS_MODEL=seq_static.pte \
  -DEXECUTORCH_BUILD_EXTENSION_MODULE=ON -DEXECUTORCH_BUILD_EXTENSION_DATA_LOADER=ON \
  -DEXECUTORCH_BUILD_EXTENSION_FLAT_TENSOR=ON -DEXECUTORCH_BUILD_EXTENSION_NAMED_DATA_MAP=ON \
  -DEXECUTORCH_BUILD_EXTENSION_TENSOR=ON -DEXECUTORCH_BUILD_EXECUTOR_RUNNER=OFF \
  -DEXECUTORCH_BUILD_TESTS=OFF -DEXECUTORCH_BUILD_DEVTOOLS=OFF -DEXECUTORCH_OPTIMIZE_SIZE=ON
```

Link: `--whole-archive` on `libxnnpack_backend.a` and `libexecutorch_selected_kernels.a`, because both register themselves through static constructors. Do not also force-link `libportable_ops_lib.a`: registering the kernels twice aborts at start (signal 6).

## Exporting a model shaped like `math.seq`

`export_seq.py` builds conv1d(4→64) → conv1d(64→128, stride 2) → 2-layer BiLSTM H=160 → linear 222. These are the dimensions in the `math.seq` header.

- **Fixed length:** `nn.LSTM` is unrolled per time step. With T=200 inputs (100 steps after the stride-2 conv) the graph has 205 XNNPACK delegate calls, plus 400 `split_with_sizes_copy`, 408 `squeeze_copy`, 2 `flip`, 2 `full` and `log_softmax` left to the portable kernels.
- **No dynamic length:** export with a dynamic T fails ("specialized value of 200"). You would need one program per length bucket.
- **Size:** the `.pte` is 5.6 MB fp32. `export_q.py`, with XNNPACK dynamic int8 per-channel quantization, gives 5.4 MB: the unrolled LSTM weights stay fp32. Your own `math.seq` is 1.1 MB.

## Run it on the Kobo (what I could not do)

The build produces static ARMv7 binaries that need nothing installed (not committed to git; rebuild them with the recipe above):

```bash
# on the Kobo, over SSH or telnet, after copying device-bench/ to /mnt/onboard/.adds/etbench
cd /mnt/onboard/.adds/etbench
./et-bench-armhf-static seq_static.pte 200 4 5            # ExecuTorch + XNNPACK fp32, T=200 -> 100 steps
./seq-bench-armhf-static /mnt/onboard/.adds/mathbook/models/math.seq 200   # your own seq.c, same length
```

Under qemu-user on an x86 host, both ran correctly: ExecuTorch about 300 ms, your scalar C 760–1200 ms. Natively on x86, your C takes 48 ms. qemu timings do **not** predict Cortex-A53 timings. Measure on the device.

## Fixed export (22 Dec 2026): length buckets + weight cache

`export_seq2.py` replaces `nn.LSTM` with the same LSTM written as explicit steps (linear, slice, sigmoid, tanh, cat), which XNNPACK takes whole. Checked: differs from `nn.LSTM` by < 1e-6, and ExecuTorch's output matches PyTorch to 9.5e-7.

| | Old (`seq_static.pte`) | New (`seq_buckets.pte`) |
|---|---|---|
| Lengths accepted | 200 only | `forward_64`, `forward_128`, `forward_256`, `forward_512` (pad to the next bucket) |
| XNNPACK pieces per run | 205 | 2 |
| Ops left to portable kernels | 400 split, 408 squeeze, 2 flip, 2 full, log_softmax | 8 full, 1 log_softmax |
| File size | 5.6 MB (1 length) | 7.4 MB (4 lengths; weights stored once) |

**Runtime: build with `-DEXECUTORCH_XNNPACK_ENABLE_WEIGHT_CACHE=ON`** (the Android and Apple presets already do; the default is OFF). Without it, every unrolled step packs its own copy of the recurrent weights. Measured under qemu (relative values only):

| Runtime | Bucket 64 loaded | + bucket 128 loaded | Load per bucket |
|---|---|---|---|
| No weight cache | 73 MB | 184 MB | ~160 ms |
| **Weight cache** | **22 MB** | **23 MB** | **~60 ms** |

`et_c.h` gains `et_load_method()` and `et_run_method()`; `bench2.c` picks the bucket and pads by repeating the last point. Device binary: `bench2-wc` (static, armhf, weight cache on).

Caveats:
- The model has **random weights** with `math.seq`'s shapes. Speed and memory are representative; recognition quality is not. The next step is converting `math.seq`'s weights.
- Padding at the end is seen first by the backward LSTM. Check accuracy with real weights, or train with padding.
