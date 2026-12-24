# Your Kobo Libra Colour: measured facts (read over USB on 22 Dec 2026)

Source: the Kobo's drive, mounted on your Mac (`/Volumes/KOBOeReader`), read-only. The database was copied to the Mac before reading, then the copy was deleted. Serial number, account ids, tokens and cookies were not printed.

## Firmware and device

| Item | Value | Where it comes from |
|---|---|---|
| Firmware | **4.46.23852** | `.kobo/version`, field 3; `EarliestChangeLog=4.46.23852` |
| Kernel | **4.9.77** | `.kobo/version`, fields 2, 4 and 5 |
| Product id | 390 = Libra Colour (N428, "monza") | `.kobo/version`, last field |
| Retailer build | `affiliate=DartyFnac` | `.kobo/affiliate.conf` |
| Locale / Wi-Fi region | fr, FR | `Kobo eReader.conf` |
| **Beta firmware** | **`AcceptPreviewUpgrades=true`** | `[FeatureSettings]`. This Kobo accepts preview firmware, so it can jump to 5.x/6.x, which breaks NickelMenu upstream and probably your `ntp` FIFO poke. **Turn this off while you develop.** |
| Stylus | Used (`StylusUsageDetected=true`) | conf |
| Built-in SSH | Present but disabled: `.kobo/ssh-disabled` says "Rename this file to ssh-enabled, reboot, ssh root@<ip>" | `.kobo/ssh-disabled` |
| Screen | 1264×1680, 300 dpi, 32 bpp, stride 5056, fb 8,494,080 bytes, native rotation 1 | `mathbook.log` (FBInk) |
| Touch transform | swap=1, mirror x=0, mirror y=1 | `mathbook.log` (FBInk quirks), same as KOReader's `touch_mirrored_y = true` |

## Input devices (from your app's own log)

| Node | Name | Your app | Grab result |
|---|---|---|---|
| event0 | `gpio-keys` (page buttons + hall sensor) | keys | **"could not grab"** on every launch → already held exclusively by someone else, almost certainly Nickel |
| event1 | `Elan Touchscreen` | touch, x 0–1680, y 0–1264, pressure 0–4095 | grabbed |
| event2 | `kx122-accel` | skipped by the current code | **Correction:** these log lines came from launches before `ed27fb3` (20 Dec), which skips the accelerometer. The installed build has the fix. To confirm with a fresh log or the session recorder. |
| event3 | `bd71828-pwrkey` | keys | **"could not grab"** → held by Nickel |

Consequences for the report:

- **Correction:** Nickel *does* keep the power button and the cover. Your grab fails, so the "probable bug" in REPORT.md §7 is wrong.
- **Correction:** because Nickel holds event0 and event3 *exclusively*, your app receives **no** power or cover events at all (0 logged events from dev0 or dev3). Reading them "without grabbing" is therefore impossible while Nickel holds them. Sleep detection must stay on other signals: the framebuffer change, which works (logged "Nickel drew over 37% of the screen (sleep screen)"), and the clock jump on resume, which already works ("woke up after 78 s asleep").
- **Corollary:** page-turn buttons (on event0) never reach your app either, unless Nickel releases the grab.
- Stylus events seen on event1: `ABS_MT_TOOL_TYPE` (code 55), `BTN_STYLUS` 331 (eraser end) and `BTN_STYLUS2` 332 (button). Code **236** appears about 1400 times; that is `KEY_BATTERY`, which Elan panels use for the pen's battery or proximity report. Ignore it, but don't log every one.

## Real performance on the device (not emulated)

Your recogniser's own timings from `mathbook.log`, on the Libra Colour:

| Strokes | Points | Time |
|---|---|---|
| 2 | 34 | 59 ms |
| 4 | 57 | 97 ms |
| 8 | 78 | 129 ms |
| 10 | 153 | 263 ms |
| 8 | 170 | 277 ms |
| 14 | 167 | 288 ms |
| 13 | 199 | 327 ms |

That is about **1.6 ms per input point**, linear, with scalar C. A typical formula takes 100–330 ms, which is usable already. NEON would mainly help long lines. This replaces the guesses in REPORT.md §6: the real number is at the low end of my 300–600 ms estimate for T=100. Model loading is logged separately ("formula model loaded, text model loaded, 51068 words").

## Nickel behaviour while your app runs

- "light suspend of N s": logged hundreds of times, 3–53 s each. Nickel suspends the CPU between inputs even with your app in front.
- "keep awake: told Nickel there is activity": the `ntp` poke works on 4.46.23852. "Nickel auto-sleep after 5 min" (AutoSleepMinutes) was read.
- The screen guard repaints mostly two regions: `617x85 at 0,36` (Nickel's status bar, dozens of times) and `89x53 at 920,68` / `89x57 at 720,64` (likely battery or Wi-Fi icons). Full-screen restores happen after wake-up.
- "device was asleep: quitting" appears 4 times.

## Stock notebooks: the format is readable

- Location: `/mnt/onboard/My Notebooks/*.nebo` (sub-folders allowed, for example `journal/`). Exports go to `Carnets exportés/` and `Annotations exportées/`.
- Database: rows in `content` with `ContentType 6`, MimeType `application/vnd.myscript.nebo+text` (advanced notebook) or `application/vnd.myscript.nebo+raw` (basic). The per-notebook pen state is stored in `Kobo eReader.conf` under `[IInkSettings]`.
- `.nebo` = **ZIP** archive:
  - `meta.json`: format-version, Document_Version, `iink-user-metadata.kobo` with {dpi, geometry, device, app versions}
  - `rel.json`: pages and their versions, plus cross-page objects
  - `index.bdom`: magic `BDOM`, version 2
  - `pages/<id>/meta.json`, `page.bdom` (`BDOM` tree with keys such as `analyzerStroke`, `borderLeft`), `style.css`
  - `pages/<id>/ink.bink`: magic **`BINK`**, version 5, columnar channels (`X`, `Y`, …) with units (`mm`)
- MyScript recognition resources: `.kobo/iink/{text-fr_FR, math, diagram, raw-content}`.
- So importing Kobo notebook ink into your app (and maybe exporting back) is a realistic reverse-engineering target: the ink is in `BINK`, separate from MyScript's recognition state in `BDOM`.

## Database

- `KoboReader.sqlite`: `DbVersion` = **176**; 657 `content` rows (EPUB, PDF, nebo); `Bookmark` has a `Color` column (colour highlights).
- Also present: `BookReader.sqlite`, `fonts.sqlite`, `device.salt.conf`.

## Homebrew installed

- NickelMenu (`.adds/nm/`): one entry, "Ouvrir mes apps" → `.adds/mesapps/ouvrir.sh`.
- `.adds/mesapps/`: **your own launcher already exists**. `lanceur` (static ARM, stripped) reads `apps.txt` (`name|icon|description|command`) and lists Échecs and Maths. The binaries are copied to `/tmp` so that USB mode isn't blocked, and the log is copied back. This is the "single launcher" seed from REPORT.md §5; it should become the host.
- `.adds/mathbook/`: `mathbook-bin` is 3.3 MB **with debug info, not stripped**. Strip it for releases (`zig cc … -s`).
- macOS `._*` files are scattered in `.adds/` (AppleDouble). Harmless, but exclude them when you copy (`cp -X`, or `dot_clean`).

## Still unknown (needs a command on the device itself)

CPU features and frequency, real RAM and free memory with Nickel running, glibc and Qt versions on the device, `hwtcon` parameters, the `sickel` D-Bus interface, which process holds the event0 and event3 grabs, and whether `/run/kobo/udev/fifo` exists. `probe/kobo-probe.sh` collects all of these in one run.

---

## Part 2: on-device probe, 22 Dec 2026 14:19 (`kobo-probe.sh`, run from NickelMenu)

All measured [V] from `.adds/probe/probe-20261222-141954.txt` on the Kobo (1638 lines, left there; it contains the serial number and Wi-Fi details, so don't publish it as is).

| Topic | Measured | What it means for the platform |
|---|---|---|
| CPU | ARM part `0xd03` = **Cortex-A53**, running 32-bit (ARMv7 state). Features: `neon vfpv4 idiva idivt vfpd32 lpae aes pmull sha1 sha2 crc32`. `/proc/cpuinfo` says "MediaTek MT8110 board"; the kernel command line says `androidboot.hardware=mt8512`. | Compile with `-mcpu=cortex-a53 -mfpu=neon-fp-armv8 -mfloat-abi=hard` (the zig wrapper maps armv7 to `cortex_a7`, which runs everywhere including older i.MX Kobos but leaves A53 tuning on the table). No fp16 or dot-product instructions are available in 32-bit mode, so XNNPACK runs its fp32 NEON and int8 NEON kernels. |
| Cores and clock | 2 cores exist (`possible 0-1`), **only cpu0 was online**. cpufreq 600 MHz to 2.0 GHz, `mtk-cpufreq`, governor `interactive`. | Assume **1 core** for latency budgets; the second core is hot-plugged under load. Don't count on 2 threads in ExecuTorch. |
| RAM | 965 MB total; **680 MB available with Nickel running**; Nickel RSS 198 MB; no swap; 249 MB highmem. | A 5–6 MB model is nothing. Even a 100 MB model fits. Memory is not the constraint; single-core speed is. |
| glibc | `libc.so.6` → file named `libc-2.11.1.so` but it reports **glibc 2.19** (crosstool-NG 1.24). No system `libstdc++`. | Dynamically linked binaries must be built against glibc ≤ 2.19 (koxtoolchain's `kobo` target does that), or link statically. Static is what the ExecuTorch bench binaries already do. Ship your own `libstdc++` or link it statically. |
| Qt | Not found under `/usr/lib`; `rcS` still reads ahead `/usr/local/Trolltech/QtEmbedded-4.6.2-arm` (legacy line). Qt version **not determined**. | Matters only for NickelHook plugins; NickelMenu 0.6 (`libnm.so`, dated 7 Dec 2025) is installed and works, which is the evidence that counts. |
| Userland | BusyBox 1.31.1 (no `file`; has `hexdump`, `fuser`, `lsof`, `nc`, `httpd`). Kernel built with GCC 4.9.1 on 7 Nov 2025. | |
| Storage | Root `/dev/mmcblk0p10` ext4, mounted **read-write**, 678 MB free; recovery on p11; user partition p12 vfat 26.8 GB, 166 MB used. `/tmp` is tmpfs (RAM). | Your launcher's copy-to-`/tmp` trick is right: binaries run from the vfat partition block USB mode. |
| Display | `fb0` name `hwtcon`, `rotate 3`, 1264×1680, stride 5056. Panel PMICs `jd9930` + `sy7636`; temperature 23 °C, zone 7. Reading `/proc/hwtcon/*` logs `HWTCON ERR` in the kernel log. | Never poll `/proc/hwtcon` from the app. |
| Input | event0 `gpio-keys`, event1 `Elan Touchscreen` (ekth3500; reports `BTN_TOOL_PEN`, `BTN_STYLUS`, `BTN_STYLUS2`), event2 `kx122-accel`, event3 `bd71828-pwrkey`. **Nickel (pid 3326) has all four open plus `/dev/fb0`.** `/dev/uinput` exists. | Confirms the Part 1 correction: Nickel holds event0/event3 (your grab fails), it also reads the accelerometer, which your app then steals. `uinput` would let a host inject synthetic keys into Nickel if ever needed. |
| Power | `/sys/power/state`: `freeze mem`; no `mem_sleep`. Battery 99 %, design 1890 mAh, health good; −110 mA average with Wi-Fi on. | Same suspend path as KOReader's MTK code. |
| Front light | `lm3630a_led` brightness 60/100, `color` 10 (warmth); raw channels `lm3630a_leda`/`ledb`. | Write `brightness`/`color` on `lm3630a_led` only. |
| Nickel helpers | Running: `hindenburg`, `nickel`, `sickel`, `fontickel`, `strickel`, `foxitpdf`, `adobehost`, `iink … parser`, `mdpd`. FIFO **`/tmp/nickel-hardware-status` exists**; `/run/kobo` does not. | The 4.x FIFO path is the right one on this firmware. |
| D-Bus (session) | `com.kobo.watchdog.Sickel` with **Suspend / Ping / Resume** (confirmed by introspection), plus `com.kobo.myscript.Parser`, `com.kobo.nickel.Fontickel`, `com.kobo.nickel.Strickel`, `com.kobo.adobe.Reader`, `com.kobo.foxit.Reader`. `rcS` deletes `.kobo/sickel_frozen` at boot. | Pausing Nickel safely is possible: call `Suspend` on sickel first (what Cobalt does). Your current choice (Nickel keeps running, app repaints over it) remains the lower-risk option. |
| Homebrew | NickelMenu installed (`libnm.so`); no KFMon; `.adds` has `mathbook`, `mesapps`, `nm`, `probe`. | |

Open (inference, to check): Nickel's environment contains `MESAPPS_DIR`, `MESAPPS_APP` and `KO_HOME`, and its pid (3326) is next to `hindenburg` (3325), as in a boot started by `rcS`. These variable names appearing in Nickel's own environment means some script with them exported started Nickel. None of `ouvrir.sh`, `lanceur` or `echecs` contains "nickel", so the source is unknown.

---

## Part 3: probe 2, 22 Dec 2026 14:42 (`kobo-probe2.sh`)

| Topic | Measured [V] | Consequence |
|---|---|---|
| Nickel's odd environment | Nickel pid 3326, parent 1, started 1579 s after boot (boot ≈ 19 Dec 19:12, so ≈ 19:38). Its environment holds `MESAPPS_APP=echecs`, `MESAPPS_DIR`, `KO_HOME`. | **Explained.** Your old `~/Documents/kobo/mesapps/lancer.sh` exported these variables and ran `koreader.sh`. When KOReader exited it relaunched Nickel (`platform/kobo/koreader.sh` lines 633/640 → `nickel.sh` lines 196–197), and Nickel inherited them. Harmless; a reboot clears it. |
| Qt | `/usr/local/Qt-5.2.1-arm` (Qt 5.2.1, Nickel's); legacy QtEmbedded 4.6.2 and 4.8.0 still on disk. | NickelMenu/NickelHook on this firmware target Qt 5.2.1. |
| System libraries | glibc 2.19 (files named 2.11.1), **`libstdc++.so.6.0.12`** (GCC 4.4 era), zlib 1.2.4, freetype 6.6.2, libpng 1.2 and 1.6, libjpeg 62, dbus 1.3.4 (`libdbus-1.so.3.4.0`), OpenSSL 1.0.0 and 0.9.8, GLib 2.22, GStreamer 1.14, ALSA. | Link C++ statically (the system libstdc++ is far too old). Don't use the system OpenSSL. Static linking is the only thing that survives a firmware update anyway. |
| Your binaries | `mathbook-bin`, `lanceur`, `echecs`: all **statically linked** (checked with `file` over USB). | They don't depend on the system glibc, so a firmware update doesn't break them by itself. |
| Kernel | `PREEMPT`, **`HZ=100`**, `NR_CPUS=8`, `HOTPLUG_CPU`, `CGROUPS`, `CPUSETS`, `ZRAM`, `FUSE_FS`, `PERF_EVENTS` (paranoid 3), `SECCOMP`, `KERNEL_MODE_NEON`, `PM_AUTOSLEEP`, `PM_WAKELOCKS`, `ANDROID`. Modules: only Wi-Fi/Bluetooth (`wlan_drv_gen4m`, `wmt_*`). | Sleep and timer granularity is 10 ms; input events still arrive on interrupts. zram exists if memory ever gets tight. |
| CPU | cpu1 offline again (`online=0`), no hot-plug knobs in the usual places. Thermal: CPU 25 °C, trip points 65/75/85/92/97 °C. | One core is the norm. Heat is not a factor. Probe 3 loads two threads to see if cpu1 wakes. |
| Suspend | **560 successful, 311 failed** suspends; last failures in `14000000.hwtcon`, errno −16 (busy), at freeze and suspend. Wake sources dominated by `hwtcon_wakelock` and `cmdq_wakelock`. | Something keeps the display controller busy when the Kobo tries to sleep. Inference to verify: repaints from `guard_screen` racing the suspend. The app should stop all refreshes as soon as it sees the screen being blanked. |
| Display | `/sys/class/graphics/fb0/device/waveform_modes`: init 0, du 1, gc16 2, gl16 3, glr16 4, a2 6, gck16 8. Waveform `/data/init_bin/wf_lut.gz`. VCOM −1411 mV. `cfa_mode` EINK_NORMAL. Writable-looking knob `force_update_mode` (−1). | The waveform list is readable at runtime: the SDK should read it rather than hard-code mode numbers. |
| Pen (from capability bits) | Elan `ekth3500` reports `BTN_TOOL_PEN`, `BTN_TOUCH`, `BTN_STYLUS`, `BTN_STYLUS2`, `KEY_BATTERY` (236), `ABS_X/Y`, `ABS_PRESSURE`, **`ABS_TILT_X/Y`**, and multitouch with **`ABS_MT_DISTANCE`** (hover) and `ABS_MT_TOOL_TYPE`. | Tilt and hover exist in the hardware: ink can use tilt for stroke width and hover for a cursor. Probe 3 captures real values. |
| D-Bus services | `com.kobo.myscript.Parser.parse(localeName s, localPath s) → a{sv}`; `com.kobo.nickel.Fontickel` (`fonts`, `pathsForFont`, `bestFontForLanguage`, …); `com.kobo.nickel.Strickel` (language detection). Nickel itself is `:1.10` but exports nothing at `/`. | Kobo's MyScript recognizer can be called with a file path: possibly a free, high-quality handwriting recognizer for notebooks (proprietary; untested). |
| Nickel's open files | event0, event1 twice each; event2, event3, fb0, `/dev/ntx_io`, the FIFO, the front-light `color` file, both SQLite databases. | |

---

## Part 4: probe 3, 22 Dec 2026 14:52 (`kobo-probe3.sh`)

**Damaged report: resolved.** The first read showed stale blocks (including an older `progress.txt`). After a clean eject, a Kobo reboot and a fresh mount, the same files read back **clean** (0 bad pen records). It was macOS serving cached blocks from an earlier mount, not filesystem damage. Lesson: always eject the Kobo before it writes, and remount before reading what it wrote.

**CPU (section 2):** cpu1 is hot-plugged **on demand**. It was offline at rest, then came online about 4 s into pen drawing and stayed online under two busy threads, with cpu0 at 2.0 GHz. No `/proc/hps` or `/proc/ppm` interface. ExecuTorch can use 2 threads under load; the first ~100 ms of a burst may run on one core.

**Firmware baseline (section 3):** `install.log` shows 5 installs, the last two being the current revision `bfb5eba6…` (installed 19 Dec 19:38). md5: nickel `0100ce8e…`, libnickel `ff0d6f9c…`, sickel `089a2d2b…`, rcS `6a553029…`. Every path our apps rely on is present: the FIFO, fb0, event1, uinput, the front-light files, `waveform_modes`, `force_update_mode`, `/sys/power/state`, `/proc/hwtcon/cmd`. Full waveform list: init 0, du 1, gc16 2, gl16 3, glr16 4, a2 6, gck16 8, glkw16 9, gcc16 10, glrc16 11. Waveform files on `/data/init_bin`: `wf_lut.gz` (2022) and `cfa_lut.gz` (colour filter, 2023). SSH: `/etc/init.d/ssh` starts `sshd` if `.kobo/ssh-enabled` exists, and **removes the root password** (`passwd -d root`) on first start, so enabling it means passwordless root on any Wi-Fi you join.

**Suspend:** counters unchanged since probe 2 (560 ok / 311 failed, hwtcon −16); nothing in the current kernel log.

**Pen, measured from 23,830 events (17 s, all valid after remount):**
- Report rate: **≈257 Hz** (median 3.9 ms between reports; 10 % at 1.9 ms, 90 % at 5.7 ms).
- Pressure (`ABS_MT_PRESSURE`) 0–3299 observed.
- Tilt `ABS_TILT_X` −27…0, `ABS_TILT_Y` −60…0.
- Hover distance (`ABS_MT_DISTANCE`) 0–15: 242 hover frames, 1838 contact frames.
- `ABS_MT_TOOL_TYPE` = 1 (pen).
- Unknown axis 0x1d with values 0–304.
- `KEY_BATTERY` (236) toggles with each pen proximity; `BTN_STYLUS` (331) pressed once.
- No finger contact was captured.
- Consequence: at 257 Hz, a stroke of 1 s is ~250 points; the app should decimate before recognition, and the ink loop must run at a few ms per event.

**Fonts:** `/mnt/onboard/fonts/kobo` has MyScriptInter-Regular and the STIX Two family (Math + Text): an open (OFL) maths font is already on the device.

**Firmware status (web, 22 Dec 2026):** 4.46 is the current stable release for the Libra Colour, and this device already runs it (4.46.23852). Kobo's own support page lists 5.18.270971 and 6.0.274403 as affected by a bug on the Libra Colour, and warns against rolling back. NickelMenu upstream doesn't support 5.x/6.x; only the unofficial Qt6 fork (nicoverbruggen, checked on 4.46.23852 and 6.0.279225) does.

---

## Part 5: first ExecuTorch measurements on the device, 22 Dec 2026 15:12 (probe 3 + `bench/`)

Static binaries from `tools/executorch/` (binaries not committed; rebuild with its README) (checksums verified on the Kobo). Model: the seq recognizer exported with a **fixed** input length of 200 points (100 output steps), XNNPACK fp32. Nickel running, Wi-Fi on.

| | Load | First run | Steady run | Notes |
|---|---|---|---|---|
| ExecuTorch + XNNPACK, T=200 | 566–647 ms | 187 ms | **108–113 ms** | 4× faster than seq.c at the same length |
| ExecuTorch, T=50 / T=100 | — | fails (`-1 outputs`) | — | Expected: the exported shape is fixed at 200; shorter input must be padded |
| Your seq.c (scalar), T=50 | 14 ms | 109 ms | 108 ms | ≈2.2 ms per input point |
| seq.c, T=100 | 5 ms | 216 ms | 216 ms | |
| seq.c, T=200 | 6 ms | 434 ms | 431 ms | |
| ExecuTorch peak memory | | | | **VmHWM 172 MB** for a 5.6 MB model |

What it means:
- **Speed:** with padding to 200, ExecuTorch always costs ~110 ms. seq.c is as fast up to ~50 points and slower beyond, reaching 4× slower at 200. For real strokes (often 100–300 points at 257 Hz before decimation), ExecuTorch wins clearly.
- **Load time ~0.6 s:** XNNPACK packs the weights at load. Load the model once per app session, never per recognition.
- **Memory 172 MB is the problem to fix.** Probable cause (inference, to verify): the unrolled LSTM produces 205 separate XNNPACK subgraphs, and each packs its own copy of the weights. Fixes to try:
  1. export with XNNPACK's weight cache, so identical weights are packed once;
  2. export the LSTM as a loop or with a dynamic length instead of unrolled;
  3. int8 quantization.

  With 680 MB free it fits today, but it's 30× the model size.
- **One core:** cpu1 stayed offline during the benchmark (`online=0`). The bench runs single-threaded; a 2-thread run is still to measure.
- **Pen data recheck:** cpu1 came online during drawing again (`0 0 0-1 …`), consistent with Part 4.

---

## Part 6: fixed ExecuTorch export on the device, 22 Dec 2026 16:08 (`kobo-bench2.sh`)

Static `bench2-wc` (weight cache on) + `seq_buckets.pte` (4 length buckets, hand-unrolled LSTM, random weights with `math.seq`'s shapes). Two passes; cpu1 stayed offline (single core). Steady-state figures from pass 1, pass 2 within ~10 %.

| Stroke | Bucket | Load bucket | First run | **Steady run** | Your seq.c (2.2 ms/point, Part 5) | Speed-up | Peak memory |
|---|---|---|---|---|---|---|---|
| 50 pts | 64 | 42 ms | 39 ms | **25 ms** | ~108 ms | 4.3× | 13 MB |
| 120 pts | 128 | 66 ms | 95 ms | **48 ms** | ~260 ms | 5.4× | 13 MB |
| 250 pts | 256 | 135 ms | 268 ms | **94 ms** | ~540 ms | 5.7× | 22 MB |
| 500 pts | 512 | 382 ms | 1545 ms | **212 ms** | ~1080 ms | 5.1× | 40 MB |

Compared with the first export (Part 5): it accepts every length up to 512 instead of exactly 200; 250 points now take 94 ms where 200 took 110 ms; and **peak memory falls from 172 MB to 13–40 MB** (40 MB with all four buckets loaded).

Design rules from this:
- **Warm up at start-up.** Loading all four buckets takes ~0.6 s, and the first run of each costs up to 1.5 s (bucket 512). Do both in the background when the app opens, so the user never waits.
- **Cap strokes at 512 points** (2 s of pen at 257 Hz); decimate beyond, or split.
- **ExecuTorch replaces seq.c on speed at every length** (4–6× faster). Keep seq.c as a fallback if loading fails.
- Still to do: convert `math.seq`'s real weights, and check accuracy with padding.

## Part 7: first full device test (launcher, Échecs, recorder, ExecuTorch package), 22 Dec 2026 18:27–18:31

Read from the logs on the device (`inkapp/data`, `inkapp/chess/data`, `mathbook/data`) and, for the books, `DateLastRead` in `KoboReader.sqlite` (read-only, no other column).

| Finding | Evidence | Cause | Fix |
|---|---|---|---|
| **Nickel opened books behind the apps** | "Sapiens" read at 18:28:30, "Votre cerveau vous joue des tours" at 18:30:55, both right after the launcher was used (18:28:13–15, 18:30:50–52) | The launcher (and Échecs' menu) act on **touch-down** and quit at once. The grab was released while the stylus was still on the glass: Nickel received the rest of the tap (its lift) and took it as its own tap on whatever its home screen shows there, a book cover. The guard in Échecs also repainted 1264×1589 at 18:29:52–53: Nickel changing view behind the app. | `release_inputs()` in `kobo.c`: keep the devices until the stylus tip and fingers are off the glass (and up to 600 ms more while the stylus hovers), then release. |
| **Échecs crashed** (`Segmentation fault` in `launch.log`, 18:30:49, on a tap) | Saved game: 12 plies, white to move. The same game and 6 000 random taps under AddressSanitizer (x86) and on the ARM build under qemu: no crash. | Unknown: no log line tells where. | Crash handler (`trace.c`): signal, fault address, pc, lr, code addresses on the stack; the binaries keep their symbols, so `addr2line` gives the line. Next crash is located. |
| **ExecuTorch never ran on the device** | Every run: "ExecuTorch run failed (N points): using the C network". `ml-compare` still said "both backends agree" (C vs C, exit 0). Peak memory 5 MB: no method was ever loaded. The same binary runs on qemu (max difference 2.3e-5). `bench2-wc` (Part 6) did run on this device. | Unknown (the wrapper did not keep the error). | The wrapper now logs the failing step and the error code (`loading forward_64: error 0x.. Name`), ExecuTorch's own log is on, `ml-compare` fails (exit 2) when a run fell back, and retries with the program read into memory (`INKAPP_ET_LOAD=file`). |
| Launcher, keep-awake FIFO, grabs | 4 launcher runs; touch grabbed each time; `gpio-keys` and the power key held by Nickel; FIFO poke works | as expected | none |
| Clock | App logs in local time (CET); `KoboReader.sqlite` in UTC (`Z`) | as expected | the system trace prints both local time and `b=` seconds since boot |

The system trace (docs/tracing.md) is the answer to "we cannot tell what happened": the next run records every input frame (grabbed or not), every file Nickel opens, every screen change and process, in one timeline.

## Part 8: second device test, with the system trace, 22 Dec 2026 19:13–19:18

2 749 trace lines (`.adds/inkapp-trace/trace.log`): 4 launcher → app → launcher round trips, Échecs, Math Workbook, ML compare, then sleep and USB.

| Finding | Evidence in the trace | Fix |
|---|---|---|
| **No book opened** (the part 7 bug is fixed) | No `file nickel opened …epub` line. Nickel received no input after any release: the only ungrabbed frames are the end of the NickelMenu tap at 19:13:41 ("1 contact already on the panel when we took it") and normal Nickel use after the launcher closed. | — |
| **Nickel's home screen flashes between two programs** (reported by the user) | Every hand-off: `screen given back to Nickel` → `screen changed 9.4%` (Nickel's picture restored, plus a flashing GC16 refresh) → the next program's first frame 0.3–0.5 s later. | Inside inkapp (`INKAPP_CHAIN`, set by `inkapp.sh`) the first program saves Nickel's screen to `/tmp/inkapp-nickel-screen`; a program that quits leaves its last frame for the next one; Nickel's screen comes back only when the list closes. |
| **Quitting Échecs took 2.5 s once** | `waited 2529 ms`; raw frames show `TOUCH=1` with `MP=0`: this panel sets `BTN_TOUCH` while the stylus merely hovers. | Contact on multitouch panels is judged by slot pressure only. |
| **ExecuTorch: XNNPACK refuses the CPU** | `XNNPACKBackend.cpp:56] Failed to initialize, XNNPACK status: 0x5` (unsupported hardware), then `Backend XnnpackBackend is not available` / `loading forward_64: error 0x20 NotFound`. | cpuinfo reads `AT_HWCAP` only under glibc; under musl it sees no VFP/NEON on a CPU the 32-bit kernel reports as "CPU architecture: 7". qemu reports 8, which hid it. `core/src/ml/cpuinfo_musl.c` supplies the hwcaps. Checked with cpuinfo's own decoder and this device's flags: refuses without it, starts with it. |
| Watcher did not stop on USB | `bd71827_ac online: 0 -> 2` | Any value other than 0 now counts. |
| Watcher outlived its 60 s tail | The device slept 146 s of the 189 s after the launcher closed; the tail counted awake time | The tail counts real time (CLOCK_BOOTTIME). |
| The system log exists | `syslogd -C500` runs; `/sbin/logread` | The watcher follows `logread -f` (`syslog` lines). |
| Power button and cover | Not readable as input (Nickel holds them), but the kernel logs them: `gpio-keys … LINE = N, state: N` | Visible in the trace through `kernel` lines. |

## Part 9: files lost after sharing the storage, 22 Dec 2026 (third test)

**What was seen.** After the third test, every file the Kobo had written since the previous USB session read back, on the Mac, as fragments of our old binaries: the trace, the apps' logs, `progress.txt`, `chess.txt`, `ml-compare.txt`, and Nickel's `Kobo eReader.conf` and `Analytics.conf`. `fsck_msdos -n` found the FAT itself consistent (no cross-links, no orphan clusters). The binaries installed in that session, the books and `KoboReader.sqlite` (not written during the test) were intact. The 2nd test's logs also had one such block, at the end of the 1st test's lines.

**Cause, as far as the evidence goes.** Test 2's trace ends with the cable (`online: 0 -> 2` at 19:18:29), Nickel closing its databases at 19:18:33 to share the storage, and `inkapp-traced` still running: it did not know `2` meant plugged, and it ran from `.adds/` with the trace open. With the storage busy, Nickel could not unmount it cleanly; the Mac then wrote the new install while the Kobo still had it mounted, and what the Kobo wrote afterwards never reached the places the disk's FAT points to. The stale blocks are those the install freed.

**Recovery.** A restart made Nickel write its settings again from memory (readable afterwards; `KoboReader.sqlite` passes `quick_check`). The apps' data came back from the backup made before the test; the 3rd test's own results are lost. The `._*` files the Mac had left in `.adds/` were removed.

**Rules since.**
- Every inkapp program quits when any charger `online` value changes to non-zero, gives Nickel its screen back and stops `inkapp.sh` (`INKAPP_USB_FLAG`).
- `inkapp-traced` stops on the cable and when Nickel closes `KoboReader.sqlite`; tested in `tests/run_trace.sh`.
- ML compare runs from a copy in `/tmp` and writes its result with a sync.
- The trace file is not inherited by programs we start.

## Part 10: fourth test, 22 Dec 2026 22:14–22:20

| Finding | Evidence | Status |
|---|---|---|
| **ExecuTorch runs on the Kobo** (the cpuinfo fix, part 8) | `ml-compare: both backends agree`, max difference ≤ 2.3e-5, same text everywhere. Math model: n=64 120 → 34 ms, n=250 426 → 113 ms, n=512 870 → 236 ms (3.7×). Text model: n=512 1110 → 215 ms (5.2×). n=3: 7 → 26 ms (fixed cost). n=600 is beyond the 512-point export and falls back to C. Peak memory 45.8 MB. The run lasted 3 min 20 s, the device suspending 5 times, from its copy in `/tmp`. | Works. ExecuTorch is faster from about 17 points; below that the C network is. |
| **USB is now safe** | Cable at 22:20:05.621: the watcher stopped in the same millisecond, Échecs quit 0.55 s later (`power …/online: 0 -> 2`), `inkapp.sh` stopped (`USB cable: stopping`). Every file the Kobo wrote read back as text. | Works. |
| No square of the list on the next app | Each hand-off: `screen flashed white`, then the app's first frame; nothing reported. | Works. |
| **NickelMenu's menu stays faintly on the list** | Starting inkapp: Nickel's last refresh of its menu area (`736,800 528x624`) 115 ms before the launcher started and 350 ms before its full refresh: one flash over a refresh still running on the panel. | Fixed: a program started from Nickel waits until the framebuffer is still for 250 ms (at most 1.5 s) and for `fbink_wait_for_any_complete`, saves Nickel's screen (now without the menu), flashes white, then draws. |
| The home-screen button read "Mes apps" | `.adds/nm/mesapps`, from the older launcher: `experimental:menu_main_15505_label:Mes apps` | Renamed to "inkapp" on the device; the label line is in `installing.md`. |
| `PM: Device 14000000.hwtcon failed to suspend: error -1` | Kernel, at each suspend attempt during and after ML compare. | Nothing of ours was drawing then; to watch. |

## Part 11: fifth test, 22 Dec 2026 22:28–22:30

| Finding | Evidence | Status |
|---|---|---|
| No shadow of NickelMenu's menu, nothing reported | Each start from NickelMenu: `waited 254 ms for Nickel to finish drawing`, `screen flashed white`, then the list. `fbink_wait_for_any_complete` failed every time (the trace now says why); the 250 ms of stillness was enough. | Works. |
| Hand-offs and USB | 5 hand-offs as in part 10; cable at 22:30:52.167, the watcher stopped in 7 ms; every file reads back as text. | Works. |
| **A stylus tap reached Nickel after closing the list** | Close tapped at 22:30:37.519 (pen-down on the ✕). The stylus then hovered 740 ms, the grab was released at 38.400 with it still hovering, Nickel's screen came back at 38.499, and the stylus touched again at 38.750 on the same spot, Nickel's top bar (Nickel redrew 12.5% of its screen at 40.0). Most likely a second tap: nothing had changed on screen for 1 s. | Fixed: closing now puts Nickel's screen back first and releases the panel once the stylus has left (up to 2 s), swallowing taps meanwhile; the list shows each tap at once (the card or ✕ inverted). |

## Part 12: sixth test, 22 Dec 2026 22:37–22:39

| Finding | Evidence | Status |
|---|---|---|
| Tap feedback works | Every tap on the list: `ev pen-down`, then `present … fast` 34–74 ms later. | Works; visual check in `device-test-backlog.md`. |
| Closing no longer leaks | `waited 704 ms for the stylus/finger to leave` (it left, no "still hovering"), then `input released`; no input reached Nickel until the user used it 9 s later. | Works. |
| **Stylus input reached Nickel while the list was starting** | Started from NickelMenu at 22:38:38.205; the panel was grabbed only at 38.959, after the 253 ms wait and the white flash: 65 hover events of the stylus went to Nickel meanwhile. | Fixed: the panel is grabbed before the waits, and what it sent before the first frame is dropped. |
| `fbink_wait_for_any_complete` | `panel wait: Function not implemented` (FBInk built without that MediaTek ioctl here). | The 250 ms of stillness is what makes the start clean. |
| Nickel drew over the list | `screen guard: restoring 577x589 at 624,56` at 22:37:54, while Nickel logged a failed sync (`oauth … invalid_request`). | The guard put the list back; nothing to do. |
| NickelMenu clean-up | The menu listed Benchmark 2, Probe device 1–3 and Ouvrir mes apps (older tools). | Removed from `.adds/nm/` (backed up); `.adds/nm/inkapp` now holds the button label and inkapp's three entries. The folders `.adds/probe/` and `.adds/mesapps/` are still on the device, unused. |

## Part 13: seventh test (Math Lab), 23 Dec 2026, 12:20 — files damaged again

**What was seen.** Read back over USB after the test, most of what the Kobo had written during it was not text any more but pieces of older binaries and of source text: the trace (16,819 bad lines against 8,545 good ones; the damage starts right after the last byte written before the previous USB session), `mathlab.log`, `launch.log`, `progress.txt`, `notebook.txt` and 4 of the 6 lesson positions. Written before that session and intact: the 285 installed files (all check sums right), the old parts of the logs, the Math Workbook archive. A second read that bypassed the Mac's cache gave the same bytes. Nickel's `KoboReader.sqlite`: `quick_check` ok, but `integrity_check` misses one row in two indexes; whether older copies have the same is unknown.

**Same pattern as part 9, without its cause.** Programs quit on the cable since then, and the fourth and fifth tests read back clean. What still held the storage, if anything did, is not known: the lines that would say it are among the damaged ones.

**What it means for the apps.**
- `progress.txt` ends with a check sum, and the first save of each day keeps the previous file as `progress.txt.bak` by renaming it, so its blocks date from an earlier day. A damaged file is noticed and the backup is read (`learn/progress.c`).
- Numbers read back for an interactive exercise are bounded (`lab_load`): a "nan" in the wrong place could crash the drawing.
- Damaged files never stopped Math Lab: hundreds of starts on files damaged at random, with the address and undefined-behaviour sanitizers.

**For the next session.** Restart the Kobo after installing and ejecting, before testing: it then reads the storage afresh. If the files come back clean, that points to the storage not being released before the USB session.

**What the readable part shows** (12:21:13–12:21:30): −/+ taps drawn in about 50 ms, results about 50 ms after the pen lifts, a new screen about 200 ms after a tap. No crash line. No interactive exercise was checked (`attempts.log` does not exist), so items 13–31 of the backlog are still open.

## Part 14: eighth test (Math Lab, the guided check), 23 Dec 2026, evening

**Moving graphs fell apart.** The learner's only complaint: graphs crumble while they move, as soon as they get complex. The whole view went out with DU, which draws black and white only and leaves a pixel alone when asked for gray (`fbink.h`, `WFM_DU`). Fixed by sending what DU can show and leaving 260 ms between two frames; to check on the device.

**The files read back old again, as in parts 9 and 13: the cause, reproduced, then confirmed on the Kobo.** This time the installed files and everything older read back intact, and the files the test wrote read back as contents that had crossed USB earlier. The Kobo had not been restarted since 22 Dec 22:28.

- The Kobo's kernel (4.9.77 sources) shares the storage by reading the block device through its page cache (`f_mass_storage.c`: `vfs_read`). A file written on the Kobo goes to the disk without passing through that cache. FAT does not empty it when unmounted (ext4 does, `invalidate_bdev`); it is emptied when the last user of the device goes (`__blkdev_put`).
- So if one program keeps a file open while Nickel shares the storage, the device never loses its last user, and the next time a computer reads, over USB, what it had read or written there **before**.
- Tried on a computer, with a small ext4 disk unmounted with `umount -l` while a file was open: the new file was complete on the disk (25600 blocks of 25600) and none of it was read through the device. After `echo 1 > /proc/sys/vm/drop_caches`: all of it.

**What follows.**
- The files are intact on the Kobo. A restart empties the cache: **restart it before connecting it**, and nothing written there should be deleted or replaced because of what a computer reads before that. The "damaged" files of parts 9 and 13 were most likely intact too.
- inkapp's programs now write everything out and empty that cache when they give the screen back to Nickel (`disk_forget_cache`).
- Which program keeps the storage open is not known. `inkapp-traced` now names those that use it, at its start and when the cable comes (`storage` lines); "from before it was last shared" points to the culprit.

**Confirmed on 24 Dec.** Read in the morning without a restart: the same old contents, byte for byte, as the evening before (3778 pages of the trace compared). The Kobo was then switched off and on, nothing else was changed, and every file read back right: the answers, the progress, the ink pages, the whole trace.

**What the check found** (13 minutes, 23:25–23:38, no crash; answers in `attempts.log`):

| Card | Answer | What it means |
|---|---|---|
| Two edges of an area brought together, then one pulled away | the other one came | A bug: with two handles on top of each other, the wrong one is taken. |
| Four small curves to tell apart | hard to see | The small drawings need to be larger or simpler. Five tries out of five were wrong, on a card where any answer would do. |
| Point on the map, line beside it | marks stay | The cause above (DU and grays). |
| `3x + 2 = 11` read as print | one mistake (`17`) | 10 strokes in 247 ms. |
| A sentence read as print | wrong | 15 strokes became a few letters and one right word. |
| Everything else | as expected | Pen and finger follow, exact values, −/+ taps, grid clean after lifting, network and paths readable, window, 5000 draws, training, language, page turns, ink, scribble, cells, sleep, way to the course and back. |
| The last part (list, Chess, archive, back to Nickel) | "works" | Not counted: answered in 14 seconds, and the trace shows that neither Chess nor the archive was opened. |

While dragging, a frame went out every 91 ms on average, about a third of what a DU refresh takes.

`PM: Device 14000000.hwtcon failed to suspend: error -1` came 80 times between 23:25 and 00:02, a few seconds to a minute apart, while Math Lab was open and Nickel was trying to sleep. Not explained yet; it may cost battery.
