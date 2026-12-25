# On-device ML: ExecuTorch on the Kobo Libra Colour

The core runs neural networks on the Kobo in one of two ways:

- **A plain C network.** It is always there and has no dependency.
- **ExecuTorch.** This is PyTorch's runtime for small devices, and it is optional.

Both run the same model and give the same answers. On the Libra Colour, ExecuTorch is **3.7 to 5.2 times faster** on real handwriting.

This page covers four topics:

- what ExecuTorch is;
- how it is built into the core;
- what was measured on the device;
- what is still missing for using it with a model of your own.

## What ExecuTorch is

ExecuTorch runs a PyTorch model without PyTorch or Python on the device. The work is split in two.

**Ahead of time, on a computer, in Python:**

1. `torch.export` captures the model as a graph with fixed tensor shapes.
2. `to_edge_transform_and_lower` turns it into ExecuTorch's operator set. It hands every part a backend can run to that backend; here the backend is **XNNPACK**, Google's optimised CPU kernels (NEON on ARM).
3. The result is one `.pte` file (a flatbuffer). It holds the graph, the weights and a memory plan worked out in advance.

**On the device, in C++:**

1. A small runtime loads the `.pte` and allocates the planned memory once.
2. For each run it executes the graph. XNNPACK runs most of the network as a few large fused calls. The few operators left over go to "portable" kernels compiled into the app.

The approach has four consequences:

- **Shapes are fixed at export.** A network that reads inputs of any length is exported several times, once per length "bucket". Input is padded up to the next bucket.
- **You compile in only what you use.** With a *selective build*, the runtime contains just the operators the `.pte` needs. That keeps the binary at about 1.8 MB more than the C version.
- **Weights are packed at load.** XNNPACK repacks weights into its own layout when a method loads. The weight cache (`EXECUTORCH_XNNPACK_ENABLE_WEIGHT_CACHE`) stores weights shared by several methods once. Without it, memory reached 172 MB on the device; with it, 13 to 46 MB.
- **There is no GPU or NPU to use.** The Libra Colour's MT8113 has two Cortex-A53 cores, running 32-bit ARMv7 userspace. XNNPACK's NEON kernels and threads are the whole gain.

## How it is built into the core

```
core/models/math.seq ──convert_seq.py──▶ math.pte  (methods forward_64 … forward_512)
pytorch/executorch ──build-runtime.sh──▶ static libraries (Zig, musl, ARMv7, XNNPACK, selected operators, weight cache)
app + core ──make ML=executorch──▶ one static binary; the .pte files go beside the .seq models
```

**The model.** The handwriting recogniser (`core/src/recog/seq.c`) is two 1-D convolutions, a 2-layer bidirectional LSTM (H=160) and CTC decoding. Its int8 weights are in `core/models/{math,text}.seq`, about 1.1 MB each. `tools/executorch/convert_seq.py` rebuilds the network in PyTorch from those weights. It writes the LSTM as explicit steps, so XNNPACK takes it whole: 2 delegate calls per run instead of 205. It exports one method per bucket of 64, 128, 256 and 512 points.

Padding is exact:

- a mask zeroes the padded steps between the convolutions;
- an index input starts the backward LSTM at the real end of the ink.

The converter stops unless three things all reproduce the golden output that `seq.c` is tested against: PyTorch, the exported graph at every bucket, and the ExecuTorch runtime.

**The runtime.** `tools/executorch/build-runtime.sh` builds ExecuTorch with the app's own toolchain: Zig, musl, static, ARMv7 with NEON. Three things were needed beyond the defaults:

- `executorch-musl-assert.patch`: ExecuTorch declares `__assert_fail` with glibc's signature, and musl rejects it.
- `zig-cc-wrapper.sh`: `zig cc` rejects XNNPACK's `-march=armv7-a` style flags, so the wrapper translates them into `-mcpu=` names.
- `core/src/ml/cpuinfo_musl.c`: cpuinfo, which XNNPACK uses to detect the CPU, reads the CPU features with `getauxval` only when built against glibc. Built against musl, it found no NEON, and XNNPACK refused to start (status 0x5). This file supplies the function with musl's `getauxval`. It was the last obstacle on the device.

**In the app.** `core/src/ml/seq_et.{h,cpp}` is the only C++ in the project: a C bridge (`seq_et_load`, `seq_et_run`, `seq_et_error`) that picks the bucket, pads, runs and returns log-probabilities. `seq.c` loads `<model>.pte` when one sits beside the `.seq` file. Decoding (best path, beam search with the word list) is the same C code for both backends.

The C network takes over when:

- the ink is longer than 512 points;
- the `.pte` is missing;
- a run fails (the log says why);
- `INKAPP_ML=c` is set.

The log names the backend of each model: `math.pte: ExecuTorch backend, inks up to 512 points`.

## Measured on the Libra Colour

Measured with `ml-compare` on 22 Dec 2026 (firmware 4.46, Nickel running), on the real `math.seq` and `text.seq` weights. Each figure is the second of two runs. The details are in [research/DEVICE-FACTS.md](research/DEVICE-FACTS.md), part 10.

| Ink | C network | ExecuTorch | Speed-up |
|---|---|---|---|
| 3 points | 7 ms | 26 ms | 0.3× |
| 64 points (math) | 120 ms | 34 ms | 3.5× |
| 250 points (math) | 426 ms | 113 ms | 3.8× |
| 512 points (math) | 870 ms | 236 ms | 3.7× |
| 512 points (text) | 1110 ms | 215 ms | 5.2× |
| 600 points | C network | C network (beyond the largest bucket) | |

- **Same results:** the log-probabilities differ by at most 2.3e-5, and the decoded text is identical at every length.
- **The break-even point is about 17 points.** ExecuTorch has a fixed cost of about 25 ms per run. Below that length, the C network is faster.
- **Peak memory** was 45.8 MB with both models and all buckets loaded. The device has about 680 MB free with Nickel running.
- **Binary size:** the app grows from 0.7 MB to 2.5 MB (stripped). The two `.pte` files are 7.4 and 7.2 MB, because the weights are stored as fp32.
- **Robustness:** the run lasted 3 minutes 20 seconds, and the device suspended five times during it without any problem.

**Not measured yet:** the latency while writing in Math Lab with the ExecuTorch package installed. This is item 4 in [device-test-backlog.md](device-test-backlog.md). Until then, the default build stays the C network.

## Limits, bluntly

- **Two bridges, not every model.** `seq_et.cpp` runs the line models on strokes, `line_et.cpp` the readers of pictures. Another kind of model needs its own bridge of about 150 lines, or a generic one: load any `.pte`, name a method, pass float tensors in and out. The core does not have that generic API yet. It is the next step if apps are going to bring their own models.
- **One runtime build per set of operators.** `build-runtime.sh` compiles in the operators of the `.pte` files it is given, and no others. A new model may need the runtime built again.
- **fp32 only.** The `.pte` files are about 7 times larger than the int8 `.seq` files. XNNPACK's int8 quantisation would shrink them. It has not been tried on the real weights, so its effect on accuracy and speed is unknown.
- **Shapes.** `convert_seq.py` exports one method per length, and pads. `convert_line.py` exports a width that varies (`torch.export.Dim`), which XNNPACK accepts, and runs the LSTM 16 steps at a time with its state handed on: no padding, same result as the original.
- **Cost.** ExecuTorch adds a C++ dependency and a 15-minute runtime build. CI keeps the result until a model or `tools/executorch/` changes.
- **One core, often.** The Kobo takes its second core offline when idle. Most measurements ran single-threaded. The second core comes online while the pen is moving, so recognition right after writing may be faster than the table shows.

## Building with ExecuTorch

You need:

- Python 3.12 with `executorch` 1.6.0 and torch 2.15 (from PyPI);
- a checkout of `pytorch/executorch` with its submodules (tested at `98f16d5`);
- cmake, ninja, PyYAML and the `ziglang` package.

`tools/executorch/build-all.sh OUT_DIR` does steps 1 to 3 in one go, downloads included, with the versions of `tools/executorch/requirements.txt`. The releases are built that way (`.github/actions/executorch`). Step by step:

1. Convert the models:

   ```bash
   mkdir -p build/pte
   ```

   ```bash
   python tools/executorch/convert_seq.py core/models/math.seq build/pte/math.pte
   ```

   ```bash
   python tools/executorch/convert_seq.py core/models/text.seq build/pte/text.pte
   ```

2. Convert the readers of text (optional, 55 MB in all). Download the three repositories named at the top of `convert_line.py` first; `pip install transformers pyyaml` for the first one:

   ```bash
   python tools/executorch/convert_line.py ppocr PP-OCRv6_small_rec_safetensors build/pte/line.pte
   ```

   ```bash
   python tools/executorch/convert_line.py pylaia pylaia-rimes build/pte/line-fr.pte
   ```

   ```bash
   python tools/executorch/convert_line.py pylaia pylaia-iam build/pte/line-en.pte
   ```

   Each run ends by comparing the program with the original network.

3. Build the runtime (about 15 minutes on 4 cores), with every kind of program it must run:

   ```bash
   tools/executorch/build-runtime.sh ../executorch build/et build/pte/math.pte build/pte/line.pte build/pte/line-fr.pte
   ```

4. Build the package:

   ```bash
   make package ML=executorch ET_BUILD=build/et ET_SRC=../executorch PTE_DIR=build/pte
   ```

The package holds `models/math.pte` and `models/text.pte` beside the `.seq` files. To go back to the C network on the device, delete the two `.pte` files, or set `INKAPP_ML=c`.

## The readers of pictures: what they cost

| | Measured | Where |
|---|---|---|
| Files | 12 MB + 22 MB per language | |
| Memory while reading | 94 MB + 12 MB of mapped files | emulator |
| Time for a line of 6 words | **not measured on the Kobo** | |

An estimate until then: the emulator needs 7 to 9 s for such a line, and it is 3.5 to 4 times slower than the Kobo on `math.pte`, which was timed on both. That makes about 2 s a line. The app shows "Reading…" meanwhile, and writes the time of each reader in the log (`recognition: reader 0, 22 strokes, 528 pixels wide, … ms`).

## Comparing the two backends on the device

The ExecuTorch package also holds `ml-compare` and `ml-compare.sh`. The script runs both backends on inks of 3 to 600 points and writes `data/ml-compare.txt`: the largest difference, whether the text matches, each backend's time and the peak memory. It runs from a copy in `/tmp`, so plugging in a cable mid-run cannot leave the storage busy. Start it from the list of the [debug version](debug.md), **ML compare**: it runs in the background for about three minutes.

On a computer, `qemu-arm-static build/kobo/ml-compare <folder with the .seq and .pte files>` runs the same check on ARM code. The times it reports mean nothing.
