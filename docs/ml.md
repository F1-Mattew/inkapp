# On-device ML: the C network and the optional ExecuTorch backend

The line recogniser (`core/src/recog/seq.c`) reads handwriting with a small network:

1. two convolutions;
2. a 2-layer bidirectional LSTM with H=160;
3. CTC decoding.

The weights are int8 in `core/models/{math,text}.seq` (about 1.1 MB each). There are two ways to compute it on the device:

| Backend | Build | What it is |
|---|---|---|
| **C network** (default) | `make kobo` | `seq.c` itself: int8 weights, plain C, one thread. No dependency. |
| **ExecuTorch** (optional) | `make kobo ML=executorch ...` | The same network and the same weights through ExecuTorch and its XNNPACK backend (NEON kernels, several threads), from a `.pte` program beside each `.seq`. |

They compute the same thing. On every length tested:

- the log-probabilities differ by at most 2.5e-5;
- the decoded tokens are identical.

`tools/executorch/convert_seq.py` checks this at conversion time.

The C network stays in every build:

- it handles inks longer than the largest bucket (512 points);
- it takes over if a `.pte` is missing or a run fails;
- `INKAPP_ML=c` in the environment forces it, which is useful to compare the two on the device.

The log says which backend each model uses: `math.pte: ExecuTorch backend, inks up to 512 points`, or `no ExecuTorch program, using the C network`.

## Why it is optional

ExecuTorch is a large C++ dependency. Stripped, the app binary grows from 0.7 MB to 2.5 MB, and the runtime build takes about 15 minutes. The measured device numbers so far come from a network of the same shape with random weights (`docs/research/REPORT.md`): 25 ms for 50 points and 212 ms for 500 points, with 13 to 40 MB of memory. Those numbers still need to be compared with the C network on the same inks. That is part of the on-device test (`docs/research/DEVICE-TEST-PLAN.md`). Until that comparison is in, the default stays the C network, which has no dependency.

## Building with ExecuTorch

1. **Programs:** convert both models. You need Python 3.12 with `executorch` 1.6.0 and torch 2.15 from PyPI. The runtime check in step 3 needs the `executorch` package's pybindings.

   ```bash
   mkdir -p build/pte
   ```

   ```bash
   python tools/executorch/convert_seq.py core/models/math.seq build/pte/math.pte
   ```

   ```bash
   python tools/executorch/convert_seq.py core/models/text.seq build/pte/text.pte
   ```

   Each run reads the int8 weights from the `.seq` file, rebuilds the network in PyTorch and exports one method per length bucket (64, 128, 256, 512 points). It stops if one of these checks fails:

   1. PyTorch on the golden ink gives the golden log-probabilities, the same reference `seq.c` is tested against;
   2. the exported form gives the same result padded to any bucket;
   3. the ExecuTorch runtime on the `.pte` gives the golden result and the same tokens.

   Padding is handled exactly:

   - a mask zeroes the padded steps between the two convolutions;
   - an index input makes the backward LSTM start at the real end of the ink.

   So a short ink in a long bucket gives the same numbers as `seq.c`.

2. **Runtime:** build ExecuTorch's static libraries with the app's toolchain (Zig, musl, armv7). Only the operators the program uses are compiled in.

   ```bash
   tools/executorch/build-runtime.sh ../executorch build/et build/pte/math.pte
   ```

   `../executorch` is a checkout of `pytorch/executorch` with submodules; it was tested at `98f16d5`. The script applies the one musl fix it needs (`executorch-musl-assert.patch`) and translates XNNPACK's `-march` flags for Zig.

3. **App:**

   ```bash
   make package ML=executorch ET_BUILD=build/et ET_SRC=../executorch PTE_DIR=build/pte
   ```

   The package then holds `models/math.pte` and `models/text.pte` beside the `.seq` files. To go back to the C network on the device, delete the two `.pte` files, or set `INKAPP_ML=c`.

## Comparing the two on the device

With `ML=executorch`, the package also holds `ml-compare` and `ml-compare.sh`. The script runs both backends on inks from 3 to 600 points (twice each; the second run is timed) and writes `data/ml-compare.txt`:

- the largest difference;
- whether the decoded text is the same;
- each backend's time;
- the peak memory.

Run it from a NickelMenu entry:

```
menu_item :main :ML compare :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/ml-compare.sh
```

On the computer, `qemu-arm-static build/kobo/ml-compare core-models-folder-with-pte` runs the same check on ARM code. Emulated times mean nothing.

## Where the code is

- `core/src/ml/seq_et.{h,cpp}` is the only C++ in the project: a short bridge that pads the ink to its bucket, runs the method and returns the log-probabilities. It is compiled only with `ML=executorch`.
- `core/src/recog/seq.c` loads `<model>.pte` if present and calls the bridge, all under `#ifdef INKAPP_EXECUTORCH`. The decoding (best path, beam search with the lexicon) is the same C code for both backends.
- `tools/executorch/` holds the converter, the runtime build script, the musl patch, and the benchmarks used for the research report.
