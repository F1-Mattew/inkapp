# An open-source app platform for the Kobo Libra Colour: review and ecosystem map

Date: 21 December 2026 (corrected 22 December with measurements from your device, see DEVICE-FACTS.md). Reviewed: `F1-Mattew/math_kobo_app` (now `F1-Mattew/inkapp`) @ `2592a69`.

> **Status (22 Dec 2026):** this is the original review, kept as written apart from marked corrections. Names are superseded: `libkink`/`kink` became **InkApp** (`core/` + `apps/`, see [../architecture.md](../architecture.md)). Measurements from the device are in [DEVICE-FACTS.md](DEVICE-FACTS.md) and replace the estimates here.

Evidence labels used throughout:

- **[V] verified**: I read the code or docs, or ran it myself.
- **[R] reported**: a forum post, issue or third-party page; I did not check the code.
- **[I] inference**: my own reasoning.

Everything was checked against code cloned on 21 Dec 2026. Commit dates are given so you can see staleness.

---

## 1. Executive summary

1. **No existing platform can host your app without rewriting its core.** Cobalt has a declarative UI only: no pixel canvas, no stylus, AGPL-3.0-only. KOReader is a document reader with a Lua UI and no ink pipeline. Plato has no stylus. Quill OS cannot run on the Libra Colour (Secure Boot). [V]
2. **Recommended path: a hybrid**, but not the one you sketched. Keep your C code. Turn it into a GPL-3.0-or-later SDK (`libkink`: core/gfx/ui/ink/recog/platform) plus a **single host process** that owns the screen, input, power and Nickel relations, with apps compiled in as modules. Copy *knowledge* from Cobalt and KOReader (the `sickel` watchdog protocol, the MTK suspend sequence, which input nodes must never be grabbed). Do not copy their code: both are AGPL.
3. **Your biggest risk is not architecture, it is firmware 5.x/6.x.** Kobo moved to Yocto, glibc 2.35 and Qt 6.5.2 [V: kobolabs `packages-v5/`]. On FW 6 the `/etc/init.d/z-nickel-hardware-status` script is gone and KOReader now also deletes `/run/kobo/udev/fifo` [V: KOReader `9daeac5`, 9 Dec 2026]. Your `ntp` poke into `/tmp/nickel-hardware-status` very probably no longer reaches Nickel there [I]. Upstream NickelMenu does not support 5.x; only Qt6 forks do [R].
4. **Three concrete bugs or risks in `kobo.c`:**
   - ~~You grab the accelerometer (`kx122-accel`) as if it were a touch panel.~~ **Wrong, withdrawn (22 Dec):** the reviewed commit already skipped it (`ed27fb3`, 20 Dec); I read older launches in the app's log. *(Also corrected 22 Dec: the power-key grab fails because Nickel already holds it, see DEVICE-FACTS.md.)*
   - You send GLRC16 as a PARTIAL update; FBInk documents it as FULL-only except on the Elipsa 2E.
   - Sleep detection by screen sampling can be replaced by cheaper, exact signals.
5. **ExecuTorch builds and runs on this hardware, but it is the wrong tool for your current recogniser.** It built and ran for 32-bit ARMv7: clean with GCC/glibc, and with your Zig musl toolchain after a 3-line patch [V, I did it]. But your BiLSTM exports as a fixed-length, unrolled graph: 5.6 MB instead of 1.1 MB, and int8 quantization does not reach it. Keep your hand-written int8 C and add NEON. Use ExecuTorch later for small transformer or CNN models; for language models, ggml is the better fit.
6. **The device is a 32-bit system on a 64-bit core.** The kernel is 4.9.77 built from `arch/arm` (`aud8113tp1-kobo_defconfig`, `CONFIG_CPU_V7=y`) [V: Kobo GPL source]. A 64-bit binary cannot run at all, so armhf is the only target.

---

## 2. Ecosystem map

The 12-month counts cover 21 Dec 2025 → 21 Dec 2026 (`git log --since`).

| Project | What it is | Language / stack | License | Kobo / MT8113 support | Maintenance | Relation to Nickel | What you can reuse |
|---|---|---|---|---|---|---|---|
| **Cobalt** ([BandarLabs/Cobalt](https://github.com/BandarLabs/Cobalt)) | App platform: launcher, signed app store, sandboxed per-app processes, browser simulator | Rust; apps talk to the `kobod` runtime over a binary protocol (`crates/kobo-protocol`) and send declarative `Screen` trees | **AGPL-3.0-only, including the SDK, no linking exception** (`Cargo.toml:116`, `SDK.md` §0) | Libra Colour N428 tested on FW 4.45.23697 and 4.46.23836; colour path and suspend/resume **untested** (`docs/DEVICES.md`). **Refuses FW 5.x.** [V] | Very active: 3595 commits in 12 months, 26 authors, but 2713/3039 of the cloned history are one author, plus an "Instinct Agent" account. First commit **2 Aug 2026**. Bus factor 1. [V] | **Stops** Nickel (SIGTERM, `kobo-hal/src/reader.rs:391`) after suspending `sickel`, restarts it on exit (`kobod/src/device.rs` header) | Ideas and measurements, not code: the `sickel` protocol (`kobo-hal/src/supervisor.rs`), the acquire/release ordering (`kobod/src/device.rs`), never grabbing the cover node (`kobo-hal/src/cover.rs`), device profiles (`docs/DEVICES.md`). **No stylus or pixel API** (`PencilBoard` is a puzzle grid, `kobo-protocol/src/pencil.rs`). |
| **KOReader** ([koreader/koreader](https://github.com/koreader/koreader)) | Document reader; 37 plugins | Lua (LuaJIT) over C through FFI | AGPL-3.0 | Libra Colour = `Kobo_monza` (`frontend/device/kobo/device.lua:595`), `isMTK`, colour, natural light; FW 5/6 handled (`kobov5` target) [V] | Very active: 867 commits, 158 authors in 12 months; FW 6.0 exit fix on 9 Dec 2026 (`9daeac5`) [V] | **Kills** Nickel and its helpers (`platform/kobo/koreader.sh:218`), handles suspend, Wi-Fi and USB itself, restarts Nickel through `nickel.sh` | The *reference* for MTK power: `Kobo:suspend()` (`device.lua:1482`: `state-extended`, `wakeup_count`, `mem`), hardware night mode through `/proc/hwtcon/cmd` (`device.lua:813`). Stylus handled as gestures only (`frontend/device/input.lua:773`), no ink canvas. |
| **koreader-base** ([koreader/koreader-base](https://github.com/koreader/koreader-base)) | C/FFI layer: framebuffer, input, blitbuffer, toolchain glue | C, Lua FFI, CMake / Make | AGPL-3.0 | `kobov5` target: `arm-kobov5-linux-gnueabihf`, glibc ≤ 2.35, Cortex-A53 tuning (`Makefile.defs:148,474`) [V] | Very active: 542 commits, 41 authors [V] | n/a | Toolchain targets; build recipes for third-party libraries on Kobo. |
| **Plato** ([baskerville/plato](https://github.com/baskerville/plato)) | Document reader | Rust | AGPL-3.0-or-later | Libra Colour known (`crates/core/src/device.rs:223`, "monza") [V] | Slow: 11 commits, 1 author; last 30 Mar 2026 [V] | Replaces Nickel during its session | Little. No stylus code (grep). |
| **Quill OS / InkBox** ([Quill-OS/quill](https://github.com/Quill-OS/quill)) | Full replacement OS plus Qt reader | C++/Qt, its own kernel and rootfs | GPL-3.0 | README: **"The Kobo Libra Colour uses Secure Boot, which makes it very difficult for us to port it to Quill OS"**; Aug 2026 commits mention N367/N428 device identification only [V] | Nearly dormant: 3 commits, 1 author [V] | Replaces the OS | Nothing for this device. |
| **kos** ([mobileread t. p=4612015](https://www.mobileread.com/forums/showthread.php?p=4612015)) | Minimal OS for the Clara Colour that runs KOReader | Shell + KOReader | Not checked | Clara Colour only; author offered Libra Colour / Clara BW "if there is interest"; installer requires FW 4.x [R] | Recent (2026) [R] | Replaces the stock userland | Watch it: it is the only "no Nickel at all" option on MT8113. Not a platform. |
| **VeraDroid / Koboweread-Colour** ([relabnz/Veradroid-Libra-Color-6](https://github.com/relabnz/Veradroid-Libra-Color-6), [lyoe/Koboweread-Colour](https://github.com/lyoe/Koboweread-Colour)) | Android 7.1 (32-bit) in a container on the Libra Colour | Android userland, binder32 kernel modules | Not checked | Libra Colour, kernel 4.9.77, needs FBInk ≥ 1.25.0-544 [R] | 2026 [R] | Runs beside or instead of Nickel | Confirms the 32-bit, 4.9.77 facts independently. Not a base for you. |
| **FBInk** ([NiLuJe/FBInk](https://github.com/NiLuJe/FBInk)) | Framebuffer and e-ink refresh library | C | **GPL-3.0-or-later** (`fbink.c` SPDX) | MTK `hwtcon` support: `HWTCON_SEND_UPDATE`, CFA colour modes, dithering (`eink/mtk-kobo.h`, `fbink.c:3300–3400`) [V] | Active but small: 22 commits, 4 authors; last 25 Nov 2026 [V] | n/a | **Keep it.** It is what everyone uses (KOReader, KFMon, VeraDroid). Pen mode (A2 + `HWTCON_FLAG_FORCE_A2_OUTPUT`) is defined in the header but deliberately not exposed (`fbink.c:3321,3337`). |
| **koxtoolchain** ([NiLuJe/koxtoolchain](https://github.com/NiLuJe/koxtoolchain)) | crosstool-ng toolchains for kobo / kobov4 / kobov5 | Shell, crosstool-ng | GPL | `kobov5` = FW 5.x, "a *much* more recent glibc" (README:82) [V] | Last commit 1 Oct 2024: **stale** (> 2 years soon) [V] | n/a | Only if you ever need dynamic linking against the stock glibc. Your static Zig/musl build avoids it. |
| **KFMon** ([NiLuJe/kfmon](https://github.com/NiLuJe/kfmon)) | Launches scripts when a given cover image is opened in Nickel | C | GPL-3.0 | 4.x; PR #26 adds a "Nickelite OTA installer" for FW 5.18.270971 / 6.0.279225 [R] | 13 commits, 2 authors; last 7 Jun 2026 [V] | Watches Nickel's database / `inotify` | Alternative launcher with no in-process injection. |
| **NickelMenu** ([pgaskin/NickelMenu](https://github.com/pgaskin/NickelMenu)) | Menu entries injected into Nickel; `cmd_spawn` | C, NickelHook, Qt5 symbols | MIT | README line 7: **"Firmware 5.x is not supported yet."** [V] | 1 commit in 12 months (12 Jun 2026) [V] | In-process (LD_PRELOAD-style plugin) | Your launcher today. Fragile across firmware. |
| **NickelMenu Qt6 fork** ([nicoverbruggen/NickelMenu](https://github.com/nicoverbruggen/NickelMenu)) | Unofficial fork with separate FW 4.x and FW 5.x/6.x builds | C, Qt6 | MIT | FW 5.x/6.x [R] | 2026 [R] | In-process | The only NickelMenu that works on FW 5/6, according to its release notes. Not upstream. |
| **Nickelite** ([open-source-arena/Nickelite](https://github.com/open-source-arena/Nickelite)) | NickelMenu fork for Qt6 FW 5+, with a native settings editor | C, Qt6 | MIT | Only the Clara BW physically tested [R] | v1.3.0, 2026 [R] | In-process | Watch it. |
| **NickelHook** ([pgaskin/NickelHook](https://github.com/pgaskin/NickelHook)) | Framework for in-process Nickel mods | C | MIT | FW 4.x (Qt5) [V] | 2 commits in 12 months [V] | In-process | Only if you write a Nickel mod (for example a "notebook export" hook). |
| **NickelDBus** ([shermp/NickelDBus](https://github.com/shermp/NickelDBus)) | Exposes Nickel signals and methods on D-Bus | C++/Qt5, NickelHook | MIT | FW 4.x only [I: Qt5 + NickelHook] | **Last commit 28 Apr 2024: stale** [V] | In-process | Signals include `ndbViewChanged`, Wi-Fi, `pfmDoneProcessing`; methods include `pwrSleep`, `mwcToast`, dialogs (`src/ndb/NDBDbus.h:49–127`). **No "about to sleep" signal.** |
| **kobopatch** ([pgaskin/kobopatch](https://github.com/pgaskin/kobopatch)) | Binary patches for Nickel | Go | MIT | FW 4.x [V] | 1 commit in 12 months [V] | Patches `libnickel` | Not needed. |
| **kobopatch-webui** ([nicoverbruggen/kobopatch-webui](https://github.com/nicoverbruggen/kobopatch-webui)) | Browser installer for NickelMenu, NickelHome, KOReader, fonts | Web | Not checked | Says FW 6.x is supported for NickelMenu (fork), NickelHome, KOReader [R] | 2026 [R] | Installs the mods above | The best distribution channel to copy for end users. |
| **NickelHome, NickelBar, NickelDissolve** (nicoverbruggen et al.) | Small Nickel mods | C / NickelHook | Not checked | NickelBar reported working on Libra Colour FW 6.0.279225 [R] | 2026 [R] | In-process | Shows that in-process mods are being ported to Qt6 by a few people. |
| **Kobo GPL sources** ([kobolabs/Kobo-Reader](https://github.com/kobolabs/Kobo-Reader)) | Kernel, U-Boot, busybox and Qt sources Kobo must publish | Various | GPL-2.0 (kernel), LGPL/GPL (Qt) | `hw/mt8113-libraC_vision7/` (kernel + bootloader, updated 15 Nov 2024); `packages-v5/` = **Qt 6.5.2** (6 Sep 2025) [V] | Updated per hardware or firmware wave [V] | n/a | Kernel uapi headers (`hwtcon`, Elan) as documentation. **Nickel, `libnickel`, `sickel` and MyScript `libiink` are proprietary and not published.** |
| **ExecuTorch** ([pytorch/executorch](https://github.com/pytorch/executorch)) | On-device inference runtime | C++17 | BSD-3 | Built by me for armv7 glibc (clean) and musl (3 fixes), see §6 [V] | Very active [V] | n/a | Runtime, XNNPACK. |
| **ggml / llama.cpp** ([ggml-org/llama.cpp](https://github.com/ggml-org/llama.cpp)) | LLM / tensor runtime | C/C++ | MIT | AArch32 NEON compatibility shim in `ggml/src/ggml-cpu/ggml-cpu-impl.h:87` [V]; armv7 CI status not checked | Very active | n/a | The best choice for small LLMs (§6). |
| **ncnn** ([Tencent/ncnn](https://github.com/Tencent/ncnn)) | CNN inference | C++ | BSD-3 | Ships `toolchains/arm-linux-gnueabihf.toolchain.cmake` [V] | Active | n/a | Vision models. |
| **LiteRT (TFLite)** | Inference runtime | C++ | Apache-2.0 | Official CMake armhf cross-compile guide ([cmake_arm](https://developers.google.com/edge/litert/build/cmake_arm)) [R] | Active | n/a | Alternative to ExecuTorch with a dynamic-shape LSTM op. |
| **ONNX Runtime** | Inference runtime | C++ | MIT | Build docs list ARM32v7 Linux as supported; Alpine ships armv7 packages in 2026 [R] | Active | n/a | Heavier; fine for tests. |

**What doesn't exist** [V, from grep and READMEs]: a shared, maintained e-ink UI toolkit in C; a Qt QPA plugin for Kobo that is usable outside Nickel (Nickel's `-platform kobo` plugin is proprietary); an open stylus or ink stack for Kobo. Your `ink/`, `recog/` and refresh-debt logic are the parts with no equivalent anywhere.

---

## 3. Verified device facts: Kobo Libra Colour (N428)

| Fact | Value | Status and source |
|---|---|---|
| Codename / product id | `monza`, N428, device code 390 | [V] KOReader `device.lua:595`; Cobalt `docs/DEVICES.md` |
| SoC | MediaTek MT8113(T), dual-core Cortex-A53, 2 GHz | [R] Good e-Reader, TechRadar; the kernel tree is `mt8113-libraC_vision7` [V] |
| Kernel | **Linux 4.9.77** | [V] `Makefile` of the Kobo GPL drop; Cobalt measured 4.9.77 on FW 4.45 and 4.46 |
| Kernel architecture | **32-bit ARM** (`arch/arm/configs/aud8113tp1-kobo_defconfig`, `CONFIG_CPU_V7=y`, `CONFIG_NEON=y`, `CONFIG_HIGHMEM=y`) | [V] Kobo GPL source. No arm64 defconfig exists for MT8113. So **userland is armhf, and 64-bit binaries cannot run at all.** |
| RAM | 1 GB | [R] retailer listings. **Measure:** `cat /proc/meminfo` with Nickel running. |
| Storage | 32 GB | [R] |
| Display | 7" E Ink Kaleido 3, 1264×1680, B/W 300 ppi, colour 150 ppi | [R] TechRadar |
| Display controller | MediaTek `hwtcon` (`drivers/misc/mediatek/hwtcon/`), ioctls `HWTCON_SEND_UPDATE` 0x2E, `WAIT_FOR_UPDATE_COMPLETE` 0x2F, `SET/GET_CFA_MODE` 0x50/0x51, global night mode through `/proc/hwtcon/cmd` | [V] kernel source; FBInk `eink/mtk-kobo.h`; KOReader `device.lua:813` |
| Framebuffer | 32 bpp | [V] FBInk comment `fbink.c:3305` ("later devices … no longer support anything else than 32bpp") |
| Touch + stylus | Elan `elants_i2c` (HID over I²C). Pen is reported as an MT slot with `MT_TOOL_PEN`, pressure, tilt, hover, and `BTN_STYLUS` for the barrel button | [V] `drivers/input/touchscreen/elants_i2c.c:2297–2366`; `CONFIG_TOUCHSCREEN_ELAN=y` |
| Stylus | Kobo Stylus 2 (active, battery) | [R] Best Buy and TechRadar reviews |
| Power key / cover | Power key is a separate node, `bd71828-pwrkey`; the hall sensor is on `gpio-keys` as `EV_KEY` 35 | [V] in Cobalt's measured notes `kobo-hal/src/cover.rs:1–27` (measured on MT8113 devices; not re-checked by me on N428) |
| Suspend | Kernel state `mem` (no `standby`, no `mem_sleep` file); Nickel sets `/sys/power/state-extended` around suspend | [V] KOReader `device.lua:1057,1517,1583` |
| Freeze watchdog | `/usr/local/Kobo/sickel`, D-Bus `com.kobo.watchdog.Sickel` with `Suspend`, `Ping`, `Resume`; 10 s fuse; reboots when Nickel stops pinging | [V] in Cobalt `kobo-hal/src/supervisor.rs:1–140` (reverse-engineered on device) |
| Boot security | Secure Boot | [R] Quill OS README. Consequence: no custom kernel, and kernel modules must match the stock build ([R] VeraDroid). |
| Firmware lines | 4.45.23697, 4.46.23836 (Cobalt-tested); **5.18.270971 and 6.0.279225 exist for this device** | [V] Cobalt matrix; [R] KFMon PR #26, idetedi/koreader PR #1 (Libra Colour on 6.0.279225) |
| FW 5/6 userland | Yocto, glibc up to 2.35 (koreader-base `kobov5`), **Qt 6.5.2** | [V] koreader-base `Makefile.defs:148`; kobolabs `packages-v5/` |

**How firmware updates broke homebrew** [V/R]:

- **4.x → 5.x:** Qt5 → Qt6 and a new toolchain broke NickelMenu, NickelHook, NickelDBus and kobopatch (NickelMenu README; [mobileread p=4599996](https://www.mobileread.com/forums/showthread.php?p=4599996)).
- **5 → 6:** `z-nickel-hardware-status` was removed, so KOReader's return to Nickel hung on the boot animation until 9 Dec 2026 (`9daeac5`).
- **Reported:** a firmware bug that deletes NickelMenu ([NickelMenu thread p. 106](https://www.mobileread.com/forums/showthread.php?t=329525&page=106)).

**Measure on your own device** (this decides a lot):

```bash
cat /mnt/onboard/.kobo/version; uname -a; cat /proc/meminfo | head -5
cat /proc/cpuinfo | grep -E "Features|CPU part"     # expect neon vfpv4 idiva ... and CPU part 0xd03 (A53)
for e in /sys/class/input/event*; do echo "$e $(cat $e/device/name)"; done
ls -l /tmp/nickel-hardware-status /run/kobo/udev/fifo 2>&1
ps | grep -E "nickel|sickel|hindenburg"
```

---

## 4. The three paths

| | **1. Your own SDK** | **2. Build on an existing platform** | **3. Hybrid: your libraries + someone else's launcher and lifecycle** |
|---|---|---|---|
| **Concretely** | `libkink` + host process + apps as modules; NickelMenu / KFMon to launch | (a) Cobalt app in Rust; (b) KOReader plugin in Lua | (a) Cobalt runtime extended with a raw-surface + pen API, your C behind it; (b) KOReader plugin calling `libkink.so` through FFI, blitting into KOReader's framebuffer |
| **Effort** | Medium. ~80% of the code exists. Work: split `src/`, add a host, fix the Nickel layer. 4–8 weeks part-time. [I] | (a) **Very high.** Cobalt has no stylus, no pixel canvas and no fast refresh path. You would rewrite the formula engine and ink UI as declarative nodes, which is impossible for ink. (b) **High.** Ink through KOReader's Lua gesture pipeline; latency risk. [I] | (a) High, and it depends on one maintainer accepting an AGPL core change. (b) Medium-high: two input loops fighting, KOReader's refresh scheduler vs your debt logic. [I] |
| **Reach** | Zero users today; NickelMenu users can install it with one line | Cobalt: young, its own subreddit, no public install count [R]. KOReader: by far the largest Kobo homebrew audience [I] | Inherits the host's users |
| **License** | You choose: GPL-3.0-or-later (forced only if you link FBInk statically) | Cobalt: your app *must* be AGPL-3.0-only (SDK.md). KOReader: AGPL-3.0 | GPL-3+ code can be combined with AGPL-3 (GPLv3 §13), but the combined work is AGPL, and Cobalt's `-only` blocks a "v4 or later" | 
| **Language** | C11 stays | Rust (Cobalt) or Lua (KOReader) | C behind a Rust or LuaJIT FFI boundary |
| **Nickel / firmware risk** | **You** own it (see §7). Coexistence is fragile on FW 5/6. | Shared with an active team (KOReader: 158 authors). Cobalt refuses FW 5.x outright. | Same as the host |
| **Main risk** | Bus factor 1 (you) | Your product doesn't fit the host's model | Two owners of the screen and the input |

**Recommendation: path 1 now, designed so that path 3b stays open.** Do not choose Cobalt.

The deciding detail between Cobalt and KOReader is not licence or reach. It is that **neither has a pen-ink path, and Cobalt's protocol cannot express one** (screens are trees of nodes, `kobo-protocol/src/lib.rs:1069`). KOReader *could* host a native C widget through FFI, because koreader-base is C underneath. So keep `libkink` free of global state (no `static` platform singletons in `gfx`, `ink` or `recog`). Then a KOReader plugin wrapper stays a weekend's work if you ever want that audience.

---

## 5. Target architecture

### 5.1 Single host process, apps as modules (recommended for v1)

```mermaid
flowchart TB
  subgraph Launch
    NM[NickelMenu / Qt6 fork / KFMon] -->|cmd_spawn| SH[kink-host.sh]
  end
  SH --> HOST
  subgraph HOST["kink-host (one static armhf binary)"]
    direction TB
    LC[Lifecycle: launcher screen, app switch, crash guard]
    subgraph SDK["libkink (GPL-3.0-or-later, static)"]
      CORE[core: alloc, utf8, files atomic, log, settings]
      GFX[gfx: Canvas + tint, fonts, math, richtext]
      UI[ui: immediate-mode widgets]
      INK[ink: pens, eraser, lasso, undo, MBINK]
      REC[recog: seq int8 + NEON, symbol engine, lexicon]
      ML[ml: et_c wrapper, optional]
      PRES[present: row diff, dirty rects, DU/ink debt]
      PLAT[platform: kobo / sim]
    end
    APPS[apps: mathbook, notes, flashcards, ...]
    APPS --> UI & INK & REC & GFX & CORE
    LC --> APPS
    PRES --> PLAT
  end
  PLAT -->|FBInk hwtcon ioctls| FB[/dev/fb0/]
  PLAT -->|evdev grab: touch only| TS[elants_i2c]
  PLAT -.->|held exclusively by Nickel: no events reach us| PK[bd71828-pwrkey, gpio-keys]
  PLAT <-->|D-Bus| SK[sickel watchdog]
  PLAT -.->|read-only| DB[(KoboReader.sqlite, eReader.conf)]
  HOST --> DATA[(/mnt/onboard/.adds/kink/: apps/, data/<app>/, shared/ink/, models/)]
```

What moves where, from your current `src/`:

| Now | Becomes | Notes |
|---|---|---|
| `src/core` | `libkink/core` | Add `settings.c` (per-app key/value file) and a shared `paths.c` (`data/<app_id>/`). Move `expr.c` to the mathbook app, or to `libkink/mathexpr`: it is domain code. |
| `src/gfx` | `libkink/gfx` | Unchanged. `math.c` is the crown jewel: make it a public API (`kink_math_layout`, `kink_math_draw`). |
| `src/ui` | `libkink/ui` | Becomes the public widget API (§5.3). |
| `src/ink` | `libkink/ink` | The `MBINK4` format becomes `KINK1`, documented in `docs/ink-format.md` and versioned. This is the cross-app data format. |
| `src/recog` | `libkink/recog` | Split `model_data.h` (6730 lines) into a data file in `models/`. Add a NEON int8 matvec. |
| `src/content`, `src/learn` | `apps/mathbook/` | App-specific. Leitner might become `libkink/srs` if a flashcards app appears. |
| `src/app` | `apps/mathbook/` + `host/` | `main.c` and the event loop go to `host/`; screens stay in the app. `notebook.c`'s tool and menu code → `libkink/ink/notebook_ui.c` (other apps will want the same pens). |
| `src/platform` | `libkink/platform` | `kobo.c` splits into `display.c`, `input.c`, `power.c`, `nickel.c`, `guard.c` (§7). |

### 5.2 Why one process, not one binary per app or sandboxed processes (yet)

| Option | Who uses it | Upside | Downside on this device |
|---|---|---|---|
| One binary per app, each with the full platform layer | You today; most NickelMenu scripts | Simple, crash isolation | Each app grabs input, guards the screen and fights Nickel separately; switching apps = exit + relaunch + full refresh; models loaded per process |
| **One host, apps compiled in** (busybox-style) | KOReader (plugins in one LuaJIT VM) | One owner of grab, guard and power; app switch is a function call; models loaded once; smallest RAM | One crash kills all; third parties must rebuild the host |
| Host + one process per app over a protocol | Cobalt (`kobod` + `kobo-protocol`, apps in unprivileged processes) | Isolation, third-party binaries, signed store | You need a display protocol with **pen events at 100+ Hz and pixel surfaces** (shared memory), which Cobalt doesn't have; more RAM [I] |

Start with option 2. Write the app API so that an app is `{id, name, icon, init, event, draw, suspend, resume, quit}` callbacks with no direct platform access. That interface maps cleanly onto option 3 later: the host forwards events over a Unix socket, and the app draws into a `memfd`-shared canvas.

**Crashes:** run apps inside the host with `sigsetjmp`/`siglongjmp` from a SIGSEGV handler. This is good enough to save other apps' state, show "app crashed" and return to the launcher, but it is not memory-safe. The real backstop is a tiny supervisor (the `.sh` launcher, or a fork-and-wait parent) that releases the grabs and repaints, as `platform_shutdown` does, if the host dies. Cobalt's `reader.rs` watchdog, which restarts the reader even if the platform is SIGKILLed, is the model to copy *in idea* (AGPL code, so don't copy it).

### 5.3 Public SDK API (sketch)

```c
/* kink/app.h: what an app implements */
typedef struct KinkApp {
	const char *id, *name;       /* "mathbook", "Math Workbook" */
	void (*init)(KinkCtx *, int argc, char **argv);
	void (*event)(KinkCtx *, const KinkEvent *);   /* touch, pen, keys, suspend/resume */
	void (*draw)(KinkCtx *, Canvas *);             /* full redraw; host diffs and refreshes */
	void (*pen_stroke)(KinkCtx *, const InkStroke *); /* optional: low-latency ink handled by host */
	void (*quit)(KinkCtx *);
} KinkApp;

/* kink/host.h: what the host gives apps */
void        kink_invalidate(KinkCtx *, Rect, KinkRefresh hint);     /* UI / FAST / FULL / COLOR */
InkSurface *kink_ink_surface(KinkCtx *, Rect area, const InkPen *); /* host draws strokes with DU, then flushes ink debt */
const char *kink_data_dir(KinkCtx *);   /* /mnt/onboard/.adds/kink/data/<id> */
KinkModel  *kink_model(KinkCtx *, const char *name, int min_version); /* shared, mmapped */
void        kink_settings_get/set(...);
void        kink_open_app(KinkCtx *, const char *id, const char *uri); /* app-to-app */
```

This takes from KOReader's widget model the "draw everything, host diffs" principle (your `app_refresh`) and the idea of a `UIManager` owning refresh scheduling. From Cobalt it takes the declared capabilities (`cobalt-app.json`: an app declares network, storage and so on) and the version handshake (`Hello`/`Welcome` in `kobo-protocol`). Keep it C, with no callbacks into Lua or Rust required.

### 5.4 Sharing between apps

- **Data:** files, not IPC. One directory per app; one `shared/` directory with versioned formats (ink `KINK1`, a settings `.ini`). Keep your atomic temp+fsync+rename; it is already right (`core/util.c`).
- **IPC:** not needed while there is one host. If you go multi-process later, use a Unix socket owned by the host. **Not NickelDBus**: it is dead (2024), Qt5-only and FW 4.x-only.
- **Models:** load once in the host, with read-only `mmap` (ExecuTorch `Module::LoadMode::Mmap`, already used in my wrapper; your `seq_load` should `mmap` instead of `fread`+copy). Several processes mapping the same file share the page cache anyway [I].

### 5.5 Packaging

- **Today:** a zip of `.adds/kink/` plus one NickelMenu line. Fine for testers.
- **For end users:** one `KoboRoot.tgz` is *not* needed. Nickel extracts `.kobo/KoboRoot.tgz` into `/` at boot [R, common knowledge in the community]; that is the right channel only for things outside `/mnt/onboard`, such as a udev rule or a KFMon install. Keep everything in `/mnt/onboard/.adds/kink/`, so that **uninstall = delete the folder + the NickelMenu line**.
- **Updates:** a `manifest.json` per app (id, version, sha256 of each file, minimum host version); the host checks it at start. An in-device store is a later problem. Cobalt's signed install flow (`docs/APP_STORE.md`) is the reference design if you get there.
- **Distribution:** get listed in kobopatch-webui-style installers rather than writing your own [I].

---

## 6. ExecuTorch verdict

### What I actually did [V]

Full details and files are in `tools/executorch/`.

- **Cross-builds.** I cross-built ExecuTorch main (1.8.0 tree, 21 Dec 2026) with the XNNPACK backend for `armv7 -mcpu=cortex-a7 -mfpu=neon-vfpv4`, in two variants:
  - GCC 13 + glibc, static: **clean, 1044/1044 targets.**
  - Zig 0.17.1 `arm-linux-musleabihf` (your toolchain): **fails out of the box.** Three causes: c10's glibc-specific `__assert_fail` declaration (a real musl bug: 55 errors, fixed with a 3-line patch); `zig cc` rejecting XNNPACK's `-march` strings (a Zig quirk, fixed with a wrapper); and XNNPACK `runtime.c` missing `_GNU_SOURCE`. After the fixes it builds fully.
- **C11 calling.** A C11 program calls it through a ~40-line `extern "C"` wrapper (`et_c.h` / `et_c.cpp`). A thin wrapper is enough. You need a C++ link step (`zig c++` / `g++`) and `--whole-archive` on the backend and kernel registration libraries.
- **Binary size, static, stripped:**
  - musl, runtime + XNNPACK: **1.70 MB**
  - glibc, runtime + XNNPACK + selective portable kernels for one model: **2.14 MB**
- **Export.** I exported a model with your exact `math.seq` dimensions (nfeat 4, conv 64/128, BiLSTM 2×160, vocab 222) and ran it under `qemu-arm` from the static binary: correct output shape (1×100×222).

### What it showed

| Question | Answer |
|---|---|
| Does it build for 32-bit ARMv7 hard-float, Linux, static? | **Yes** [V]. Not an upstream CI target: the only armv7 mentions are wheel-tag tests and one CMake regex (`extension/llm/custom_ops/CMakeLists.txt:52`). The Cortex-M CI (`.github/workflows/_test_cortex_m_e2e.yml`) keeps the core 32-bit-clean. |
| musl? | **Yes, with the patch.** There is an upstream `aarch64-linux-musl` toolchain example (`examples/arm/ethos-u-setup/`), but nothing for armhf musl. Send the patch upstream. |
| 64-bit binary on a 32-bit userland? | **Impossible.** The kernel is `arch/arm` (§3). armhf only. |
| Backend | XNNPACK builds with its AArch32 NEON kernels (`*-asm-aarch32-*`, `neon`, `neonfma`). On the A53 in AArch32 there is no dotprod, fp16 arithmetic or i8mm, so int8 GEMM uses the plain NEON paths [V: those options must be off]. |
| Your BiLSTM recogniser | **Poor fit** [V]. `nn.LSTM` is unrolled: 205 delegate calls plus ~800 split/squeeze ops on portable kernels for T=100. **The sequence length is fixed at export** (dynamic T fails), so you'd need one program per length bucket. `.pte` = **5.6 MB fp32, and 5.4 MB with XNNPACK dynamic int8**, against your 1.1 MB int8 file. |
| Latency | Not measurable here. qemu: ExecuTorch ~300 ms vs your scalar C 760–1200 ms for T=100; qemu is not a predictor. My estimate [I]: ~1.05 M MAC per output step × 100 steps ≈ 105 M MAC. Your scalar int8 dequantising loops on an A53 at 2 GHz: roughly 300–600 ms. A NEON fp32 or int8 GEMV (XNNPACK, or your own intrinsics): roughly 50–150 ms. **The gain is NEON, not ExecuTorch.** Run `device-bench/` on the device to replace these guesses. |
| Memory | Runtime overhead is small (a few MB) [I]. The `.pte` is mmapped. Activations for T=100 are KBs. |

### Alternatives on this exact hardware

| Runtime | 32-bit ARMv7 | Static C use | Fits your LSTM | Fits small transformers | Fits LLMs | License |
|---|---|---|---|---|---|---|
| **Your hand-written C** | Yes [V] | Native | **Best**: dynamic T, int8, 1.1 MB | Write it yourself | No | Yours |
| ExecuTorch + XNNPACK | Yes, with patch [V] | C++ wrapper, ~1.7–2.1 MB | Poor (unrolled, fixed T) [V] | Good (static shapes, XNNPACK) [I] | Its LLM runner targets 64-bit [I] | BSD-3 |
| LiteRT (TFLite) | Official armhf guide [R] | C API exists | Has a fused `UNIDIRECTIONAL_SEQUENCE_LSTM` op with dynamic length [I, from TFLite op set] | Good | Weak | Apache-2.0 (GPL-3 compatible) |
| ONNX Runtime | Listed as supported [R] | C API | LSTM op with dynamic length [I] | Good | Weak | MIT |
| ggml / llama.cpp | AArch32 NEON shim in source [V]; armv7 builds reported fragile [R] | C | No | Possible | **Best**: Q4/Q8, mmap | MIT |
| ncnn | armhf toolchain file shipped [V] | C API | Has LSTM [I] | Good for CNNs | No | BSD-3 |

**Verdict.**

1. **Keep your recogniser in C.** Add `recog/neon_matvec.c` (int8×float or int8×int8 with `vmull_s8`/`vpadal_s16`), gated on `__ARM_NEON`. This is the single best ML investment.
2. **Add ExecuTorch only when you have a model it handles well:** a CNN or transformer with fixed input shapes, such as a symbol classifier, a stroke-image encoder or a layout model. Put it behind `libkink/ml` (`et_c.h`) and an optional build flag, so the default binary doesn't pay 1.7 MB.
3. **For a small language model, use ggml.** Budget: 1 GB RAM shared with Nickel → a ≤ 360M-parameter model at Q4 (~250 MB) at a few tokens/s, at best [I]. Measure free RAM first.
4. **Model management.** Use `models/<name>/<version>/{model.bin,manifest.json}` with sha256 and a minimum runtime version, plus a `models/index.json`. Apps request models by name and minimum version through `kink_model()`, and the host loads each model once (mmap). Ship models separately from binaries (your 3 MB `models/` already is), and store the tokenizer or lexicon next to its model.

---

## 7. Nickel integration matrix

| # | Method (least → most invasive) | What it gives | FW update risk | Who uses it |
|---|---|---|---|---|
| 1 | **Read files**: `KoboReader.sqlite` (read-only, copy first), `Kobo eReader.conf`, `.kobo/version` | Books, reading state, annotations, settings (AutoSleepMinutes) | Low–medium: schema changes; [R] a FW bug that leaves the DB unclosed on Libra Colour ([t=365834](https://www.mobileread.com/forums/showthread.php?t=365834)); `Event.Checksum` salted MD5 ([R] mobileread p=4593598) means **never write** | KOReader (Kobo plugin [R]), calibre, `kobo-db-tools` crate |
| 2 | **Observe passively**: read evdev nodes *without* grabbing (power, hall sensor), poll `/sys/power/state-extended`, `CLOCK_BOOTTIME − CLOCK_MONOTONIC` jumps | Exact power press, cover, suspend and resume | **Low**: kernel interfaces, stable within 4.9.77 | Cobalt `cover.rs` (power and cover read without grabbing) [V] |
| 3 | **Coexist with grabs**: `EVIOCGRAB` on the touch panel, framebuffer guard, FIFO poke | Your app on top, Nickel alive | **Medium–high**: FIFO path moved on FW 6 [V KOReader]; Nickel redraws (Wi-Fi, status) are unbounded | You; MiniClock-style tools |
| 4 | **Launchers** (NickelMenu `cmd_spawn`, KFMon) | An entry point | **High across major FW**: NickelMenu upstream is 4.x-only [V]; Qt6 forks only [R] | Everyone |
| 5 | **D-Bus to Kobo's own services** (`com.kobo.watchdog.Sickel.Suspend/Ping/Resume` on the session bus; address taken from `/proc/$(pidof nickel)/environ`) | Hold off the freeze watchdog while Nickel is stopped or paused | Medium: undocumented, but stable 4.38→4.46 per Cobalt's tests; **unverified on FW 5/6** | Cobalt `supervisor.rs` (2 s keep-alive against Nickel's own Suspend/Resume burst) [V] |
| 6 | **Pause Nickel** (`SIGSTOP` + sickel Suspend keep-alive, `SIGCONT` on power or exit) | No Nickel drawing at all (no guard needed), no input fights, instant return | **Untested by anyone I found** [I]. Risks: Nickel's timers fire on SIGCONT (immediate auto-sleep?), Wi-Fi/USB events queued in the FIFO, sickel restarting itself on resume | Nobody (KOReader and Cobalt kill instead). **Experiment behind a flag.** |
| 7 | **Kill and restart Nickel**, own power, Wi-Fi and USB | Full control; the KOReader model | Medium: restart scripts change per FW (`nickel.sh` v4/v5/v6 branches) [V]; restart takes seconds; you must implement MTK suspend correctly | KOReader `koreader.sh:218` / `nickel.sh`; Cobalt `reader.rs` |
| 8 | **NickelDBus** methods and signals | View changes, toasts, `pwrSleep`, Wi-Fi state | **Dead for FW 5/6** (Qt5, last commit Apr 2024) [V] | NickelMenu scripts on 4.x |
| 9 | **In-process injection** (NickelHook, NickelMenu, kobopatch) | Anything Nickel can do: menus, hooks into the notebook | **Highest**: breaks every Qt or ABI jump; Qt6 forks only [R] | NickelMenu, NickelHome, NickelBar |
| 10 | **Replace the OS** (kos, Quill) | Total control | Secure Boot on Libra Colour [R]; kos is Clara-Colour-only [R] | kos |

**The Kobo Advanced Notebook files.** I could not verify the on-disk format or location. MyScript `libiink` is proprietary [V, your own `recognition.md`]. To find out on your device:

```bash
find /mnt/onboard/.kobo -newer /tmp/stamp -type f   # after creating a note (touch /tmp/stamp first)
sqlite3 /mnt/onboard/.kobo/KoboReader.sqlite ".tables"
```

Expect a proprietary MyScript container. Treat import as a stretch goal.

### Review of your coexistence hacks

| Hack (`src/platform/kobo/kobo.c`) | Verdict | Cleaner way, with evidence |
|---|---|---|
| **Grabbing every node with `KEY_POWER`** (`open_inputs`, the `keys` filter) | **Harmless in practice (corrected 22 Dec, measured):** on 4.46.23852 the grab of `gpio-keys` and `bd71828-pwrkey` fails ("could not grab" on every launch), because Nickel holds both exclusively. So Nickel keeps the power button and cover, and your app gets no power or cover events at all. **The real bug is the accelerometer:** `kx122-accel` passes the touch filter and *is* grabbed. | Skip the accelerometer explicitly. For sleep, keep the framebuffer change and the clock-jump signals (both work in your log). An exclusive Nickel grab rules out reading power events passively. |
| **Sleep detection by framebuffer change ≥ 20%** (`watch_away`) | Works, but it is a heuristic that a Wi-Fi dialog or a full-screen popup can trigger, and it costs a framebuffer sample every second. | (1) A power or cover event read without grabbing = sleep is coming: save immediately. (2) Resume: `clock_gettime(CLOCK_BOOTTIME) − clock_gettime(CLOCK_MONOTONIC)` grows by the suspended time; check it on each poll timeout (you already see the "clock jumps"). (3) Optionally poll `/sys/power/state-extended` (Nickel sets it to 1 around suspend, per KOReader's comment `device.lua:1583`; sysfs can't be inotified). Keep the framebuffer guard only for *Nickel popups*, not for sleep. |
| **`ntp` into `/tmp/nickel-hardware-status`** (`keep_nickel_awake`) | Clever, and documented in your `architecture.md` from Nickel internals. **On FW 6 the FIFO set-up script is gone** and KOReader also removes `/run/kobo/udev/fifo` [V]. Your code degrades (it sets `g_poke_off`) but then auto-sleep interrupts the user. | Short term: try both paths (`/tmp/nickel-hardware-status`, `/run/kobo/udev/fifo`) and log which one exists. Better: don't hide input from Nickel's idle timer at all. That needs either the pause model (#6) with your own inactivity timer, or the kill model (#7). There is no documented "user activity" API. |
| **Framebuffer dump at start, restore at exit** | Good. Same as Cobalt (`SCREEN_SNAPSHOT_RESTORE` stage). | Keep it. Add the restore to a supervisor so it also happens if the binary dies. |
| **Screen guard repainting over Nickel** | Necessary in the coexist model; the source of most fragility | Under pause (#6) it disappears entirely. |
| **30 s `alarm()` watchdog** | Fine | Make it the supervisor's job (fork, wait, restore), so a SIGKILL or OOM also restores the screen. |
| **`WFM_GLRC16` sent with `is_flashing = false`** (`blit`, the colour, non-full case) | **Probably wrong.** FBInk says "REAGL, GLRC16 & GCC16 should always be paired with FULL… except on the Elipsa 2E" (`fbink.c:3302`). | Set `is_flashing = true` with GLRC16. GLRC16 is the non-flashing waveform itself; "FULL" here is the update mode, not a flash. Compare both on the device. |
| **Ink with DU** | Reasonable | Nickel draws its pen with A2 + `HWTCON_FLAG_FORCE_A2_OUTPUT(_BLACK/_WHITE)` (FBInk notes, `fbink.c:3321,3337`; `mtk-kobo.h:45–47`). It is probably lower latency than DU. FBInk doesn't expose it, so issue `HWTCON_SEND_UPDATE` yourself for strokes. Measure. |

---

## 8. Migration plan

Every step leaves a working, shippable app.

**Step 1: fix the Nickel layer in place (no restructuring).** 1–2 evenings.
- In `open_inputs`, ~~stop matching `kx122-accel`~~ (already done in `ed27fb3`). Don't try to grab `gpio-keys` or `bd71828-pwrkey`: Nickel holds them exclusively on 4.46.23852 (measured), so they deliver nothing to you.
- Add resume detection from the `CLOCK_BOOTTIME − CLOCK_MONOTONIC` delta. Keep the framebuffer sampler only for popups.
- Make `keep_nickel_awake` try `/tmp/nickel-hardware-status`, then `/run/kobo/udev/fifo`, and log which one it used.
- Pair GLRC16/GCC16 with FULL. Log `.kobo/version` at start.
- **Done when:** on your device, power press → Nickel sleep screen; wake → app back on the same card; auto-sleep works; no regression in `make test`.

**Step 2: split the repo into `libkink` + `apps/mathbook` + `host/`, with no behaviour change.** About 1 week.
- Move the folders as in §5.1 and add a `libkink.a` target in the Makefile. `apps/mathbook` links against it. The simulator builds `libkink` with `platform/sim`.
- Remove remaining globals from `gfx`, `ink` and `recog` (pass contexts).
- Write `docs/sdk.md` with the `KinkApp` interface (§5.3), even though there is one app.
- Move `model_data.h` to a file in `models/` and `mmap` the models.
- **Done when:** byte-identical simulator screenshots (`tests/run_sim.sh`), the same binary size ±5%, and the same on-device behaviour.

**Step 3: host with a launcher and a second trivial app.** About 1 week.
- `host/main.c` owns the platform and shows a launcher grid when there is more than one app. Apps register through a static table (`apps/registry.c`, generated by the Makefile from `apps/*/app.mk`).
- Add `apps/scratch`: the notebook alone, no lessons. It proves the ink API is app-independent.
- App switch = `quit` → `init` without leaving the process; the screen guard and grabs stay with the host.
- Per-app `data/<id>/` and a shared `data/shared/ink/`.
- Add a SIGSEGV catcher per app, plus a shell supervisor loop that restores the framebuffer if the host dies.
- **Done when:** NickelMenu → launcher → Mathbook → back → Scratch → power sleep → wake, with no full exit.

**Then:**
4. NEON int8 matvec in `recog` (measure against `device-bench/seq-bench-armhf-static`).
5. A–B test the A2 pen-mode refresh against DU for ink latency.
6. Experimental "pause Nickel" mode behind `KINK_NICKEL=pause`: sickel `Suspend` keep-alive every 2 s through `dbus-send` (as Cobalt measured), `SIGSTOP nickel`, your own idle timer, `SIGCONT` + release on power or exit. Test on 4.46 and 6.0.
7. Firmware CI matrix: a `docs/firmware.md` table like Cobalt's, filled by testers' `kink-doctor` output (version, nodes, FIFO paths, sickel presence).
8. An optional `libkink/ml` with ExecuTorch, only when a fixed-shape model exists.
9. Packaging: `manifest.json` per app, an installer zip, then ask installers (kobopatch-webui) to list you.
10. Only if third parties show up: the multi-process host (§5.2, option 3).

---

## 9. Risks, open questions, things to measure

**Measure on your Libra Colour:**

1. `cat /mnt/onboard/.kobo/version`: which firmware *you* are on. If you are on 4.x, **decide whether to block FW updates for development**.
2. `/proc/meminfo` with Nickel running, then with your app running. This sets the RAM budget for models.
3. Input nodes: answered on 22 Dec (DEVICE-FACTS.md). Still open: which process holds the event0/event3 grabs (`kobo-probe.sh`).
4. `device-bench/`: ExecuTorch vs your C on the real A53. This replaces every latency estimate in §6.
5. GLRC16 with FULL vs PARTIAL on Kaleido: ghosting and colour.
6. A2 pen mode vs DU: stroke latency, by filming the screen at 240 fps.
7. `dbus-send --session --print-reply --dest=com.kobo.watchdog.Sickel / org.freedesktop.DBus.Introspectable.Introspect` (with `DBUS_SESSION_BUS_ADDRESS` from Nickel's environ): is sickel the same on your firmware?
8. Where the Advanced Notebook writes its files (the `find -newer` trick in §7).

**Risks:**
- **R1. FW 6 for all Libra Colours** breaks NickelMenu upstream (Qt6 forks only), the FIFO poke and perhaps the sickel interface. *Mitigation:* support KFMon and the Qt6 NickelMenu fork as launchers; keep the Nickel layer in one file (`nickel.c`) with per-firmware branches, like KOReader's `nickel.sh`.
- **R2. Coexistence is unbounded:** any new Nickel popup is a new bug. *Mitigation:* step 6 (pause) or kill mode.
- **R3. You are the bus factor.** *Mitigation:* the SDK split and docs are what let others contribute; consider upstreaming the pen-mode refresh to FBInk (NiLuJe left a FIXME for it, `fbink.c:3335`).
- **R4. Licensing:** static FBInk makes every app in the host GPL-3.0-or-later. That is fine for an open platform, but say so in `CONTRIBUTING.md`. Never copy Cobalt or KOReader code (AGPL); the facts and measurements they document are not copyrightable, their code is.
- **R5. Kernel and Secure Boot:** no custom kernel modules, so no new drivers (for example uinput, if absent: check `/dev/uinput`).

**Open questions I could not settle here:**
- Whether `/run/kobo/udev/fifo` is Nickel's FW 6 replacement for `/tmp/nickel-hardware-status` and accepts `ntp`. KOReader only deletes it; inspect `/etc/udev/rules.d` and `/etc/init.d` on FW 6.
- Whether SIGSTOPping Nickel is safe for longer than a few minutes (Wi-Fi driver, sync, internal timers).
- The Advanced Notebook storage format.

---

## 10. Sources

**Your project**
- `src/platform/kobo/kobo.c` (`open_inputs`, `keep_nickel_awake`, `read_auto_sleep_ms`, `watch_away`, `blit`); `docs/architecture.md`; `docs/recognition.md`; `models/*.seq` headers (read by me).

**Platforms**
- Cobalt: https://github.com/BandarLabs/Cobalt (`b39de410`, 20 Dec 2026). Files: `docs/DEVICES.md`, `SDK.md`, `Cargo.toml`, `crates/kobo-hal/src/{supervisor,reader,cover}.rs`, `crates/kobod/src/device.rs`, `crates/kobo-protocol/src/{lib,pencil}.rs`. Site: https://bandarlabs.github.io/Cobalt/; [Adafruit, 1 Sep 2026](https://blog.adafruit.com/2026/09/01/cobalt-apps-and-an-sdk-for-kobo-e-readers/).
- KOReader: https://github.com/koreader/koreader (`30333ab`, 21 Dec 2026). Files: `frontend/device/kobo/device.lua`, `platform/kobo/{koreader,nickel}.sh`, commit `9daeac5` (#16526); [idetedi/koreader PR #1](https://github.com/idetedi/koreader/pull/1).
- koreader-base: https://github.com/koreader/koreader-base (`Makefile.defs`).
- Plato: https://github.com/baskerville/plato. Quill OS: https://github.com/Quill-OS/quill (README).
- kos: https://www.mobileread.com/forums/showthread.php?p=4612015.
- VeraDroid: https://github.com/relabnz/Veradroid-Libra-Color-6; https://github.com/lyoe/Koboweread-Colour.

**Building blocks**
- FBInk: https://github.com/NiLuJe/FBInk (`fbink.c` hwtcon refresh ~3290–3400, `eink/mtk-kobo.h`).
- koxtoolchain: https://github.com/NiLuJe/koxtoolchain (README).
- KFMon: https://github.com/NiLuJe/kfmon; [PR #26](https://github.com/NiLuJe/kfmon/pull/26).
- NickelMenu: https://github.com/pgaskin/NickelMenu (README line 7); [Qt6 fork](https://github.com/nicoverbruggen/NickelMenu/releases/tag/fork-v1.2); [Nickelite](https://github.com/open-source-arena/Nickelite).
- NickelHook: https://github.com/pgaskin/NickelHook. NickelDBus: https://github.com/shermp/NickelDBus (`src/ndb/NDBDbus.h`). kobopatch: https://github.com/pgaskin/kobopatch.
- kobopatch-webui: https://github.com/nicoverbruggen/kobopatch-webui.

**Kobo sources and device**
- https://github.com/kobolabs/Kobo-Reader: `hw/mt8113-libraC_vision7/kernel.tar.zst` (extracted: Linux 4.9.77, `arch/arm/configs/aud8113tp1-kobo_defconfig`, `drivers/misc/mediatek/hwtcon/`, `drivers/input/touchscreen/elants_i2c.c`); `packages-v5/` (Qt 6.5.2).
- Specs: [TechRadar review](https://www.techradar.com/tablets/ereaders/kobo-libra-colour-review), [Good e-Reader](https://goodereader.com/blog/?p=379483), [iFixit N428](https://zh.ifixit.com/Topic/Kobo_Libra_Colour_N428).

**Mobileread, firmware 5/6**
- [NickelMenu thread p.106](https://www.mobileread.com/forums/showthread.php?t=329525&page=106); [Testers for NickelMenu on 5.18+](https://www.mobileread.com/forums/showthread.php?p=4616135); [FW 5.x discussion](https://www.mobileread.com/forums/showthread.php?p=4599996); [Firmware 6.0.279225 thread](https://www.mobileread.com/forums/showthread.php?p=4623212); [NickelBar](https://www.mobileread.com/forums/showthread.php?p=4626664); [Libra Colour DB bug](https://www.mobileread.com/forums/showthread.php?t=365834); [Event checksum](https://www.mobileread.com/forums/showthread.php?p=4593598).

**ML runtimes**
- ExecuTorch: https://github.com/pytorch/executorch (`98f16d5`); my build logs and patch are in `tools/executorch/`. 32-bit app evidence: [private-mind #555](https://github.com/software-mansion-labs/private-mind/issues/555); [pytorch #141043](https://github.com/pytorch/pytorch/issues/141043).
- llama.cpp / ggml: https://github.com/ggml-org/llama.cpp (`ggml/src/ggml-cpu/ggml-cpu-impl.h`); [Better Stack guide on Pi 1](https://betterstack.com/community/guides/ai/llm-raspberry-pi/).
- ncnn: https://github.com/Tencent/ncnn (`toolchains/`).
- LiteRT: https://developers.google.com/edge/litert/build/cmake_arm.
- ONNX Runtime: https://onnxruntime.ai/docs/build/inferencing.html; [Alpine armv7 package](https://pkgs.alpinelinux.org/package/edge/community/armv7/onnxruntime).
