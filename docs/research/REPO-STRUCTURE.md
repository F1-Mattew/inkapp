# Repository structure: one core library, several apps

Date: 22 December 2026. Based on: GitHub `F1-Mattew/inkapp` (formerly `math_kobo_app`) at `11ed8d7` (main, tag `baseline-2026-12-22`), the folders in `~/Documents/kobo/` on the Mac, the Kobo itself (DEVICE-FACTS.md), and the research in this folder.

## 1. What exists today

| Where | What | In git? | Lines |
|---|---|---|---|
| GitHub `inkapp` (was `math_kobo_app`) | Math Workbook. Already holds most of the future core: `src/platform/{kobo,sim}`, `src/gfx`, `src/ui`, `src/ink`, `src/core`, `src/recog`, plus simulator, tests, CI (`.github/workflows/test.yml`), vendored FBInk and stb, GPL-3.0-or-later | Yes | 18.8k C |
| Mac `~/Documents/kobo/natif/` | Chess (`echecs.c`, `moteur.c`) and the launcher (`lanceur.c`), with **its own** screen layer (`ecran.c`, `dessin.c`, `polices.h`) | **No** | ~1.4k C + an 18.8k-line font header |
| Mac `~/Documents/kobo/mesapps/`, `research/` | Old KOReader-based launcher; notes on Nickel sleep and durable solutions, FW 4.46 analysis | **No** | |
| Mac `~/Documents/kobo_app_platform/` | **Empty folder** (created 22 Dec) | No | 0 |
| A cloud work session | REPORT.md, DEVICE-FACTS.md, probes, ExecuTorch armv7 build + fixed export + C wrapper + benchmarks | Now in `docs/research/` and `tools/` | |

Two consequences:
- There are already **two screen layers** (`src/platform/kobo/kobo.c` and `natif/src/ecran.c`) doing the same job. The core must end that.
- Half of the work, including everything measured today, is in no repository yet.

## 2. Monorepo or one repo per project?

| | **Monorepo** (core + apps in one repo) | Polyrepo (core repo + one repo per app) |
|---|---|---|
| Changing the core API and fixing every app | One commit, one CI run | One release of core, then a PR in each app repo |
| Working on apps in parallel | Separate folders + separate branches or worktrees; agents don't collide | Natural |
| Pinning a core version per app | Not needed: everything builds together | Submodule or release tag in each app |
| CI | One workflow, builds and tests everything | One per repo, plus core-compat checks |
| Different licences or owners per app | Awkward | Natural |
| Splitting later | Easy: `git filter-repo` keeps history | Merging later is harder |

**Recommendation: monorepo, now.** The core API will change every week for the next months, and the same person (you, plus agents) works on all of it. Atomic changes across core and apps matter more than independent versioning. Parallel work happens per folder and per branch. Split an app out later only if it gets its own maintainers or a different licence.

## 3. Is the existing repo enough? Yes: renamed to `inkapp`, now restructure it

It already has what a new repo would need first: GPL-3.0-or-later (required anyway by FBInk), 37 commits of history, CI, a simulator, tests, and the vendored third-party code. Starting a new repo would throw that away. What's wrong is the name and the layout: it's organised as one app.

Steps:
1. ~~Rename the GitHub repo.~~ Done: `F1-Mattew/inkapp` (the old URL redirects).
2. Restructure in one PR, moving files with `git mv` so history follows (below).
3. Bring `natif/` (chess, launcher) and this session's research in, in follow-up PRs.

## 4. Target layout

```
<repo>/
  core/                        the shared library (libinkapp-core), GPL-3.0-or-later
    include/inkapp/            public headers: the only thing apps may include
    src/
      platform/kobo/           from src/platform/kobo (screen, input, power); replaces natif/ecran.c
      platform/sim/            from src/platform/sim (desktop simulator)
      gfx/ ui/ ink/            from src/gfx, src/ui, src/ink (minus maths rendering)
      nickel/                  keep-awake, FIFO, sickel D-Bus, guard: split out of kobo.c
      ml/                      et_c.cpp (ExecuTorch wrapper) + seq.c fallback
      util/                    from src/core (utf8, util, expr if shared)
    tests/
  apps/
    math/                      from src/app, src/content, src/learn, gfx/math.c, recog layout, content/, models/
    chess/                     from natif/src/echecs.c, moteur.c (ported onto core)
    launcher/                  from natif/src/lanceur.c: becomes the host that starts apps
  third_party/                 FBInk, stb, executorch (submodule, pinned)
  tools/
    probe/                     kobo-probe*.sh, kobo-bench2.sh
    ml/                        export_seq2.py, weight conversion, recog training (tools/recog, tools/seqrec)
  docs/
    research/                  REPORT.md, DEVICE-FACTS.md, this file, Mac research/ notes
    architecture.md building.md ...
  packaging/                   NickelMenu entries, install scripts, .adds/ layout
  Makefile                     make core | make APP=math | make kobo APP=chess | make package | make test
```

Rules that keep apps parallel and the core clean:
- **Apps include only `core/include/inkapp/*.h`.** Never another app's files, never `core/src`.
- **Each app folder is self-contained:** its own sources, assets, models, tests and README. One agent per app folder doesn't touch the others.
- **Core changes go in their own PRs**, with all apps building in CI.
- **One build output per app:** a static binary, as today (measured: static binaries survive firmware changes; the system libstdc++ and glibc are too old to link against).

## 5. What goes into the core first (from the device measurements)

Everything here was measured on your Libra Colour (FW 4.46.23852) and applies to every app:
- **Input:** open touch/pen by capability, skip `kx122-accel` (already done, `ed27fb3`), don't try to grab `gpio-keys` or `bd71828-pwrkey` (Nickel holds them).
- **Pen:** ~257 Hz, pressure 0–3299, tilt X/Y, hover distance: one ink API for all apps.
- **Display:** read `waveform_modes` from sysfs instead of hard-coding; stop refreshing as soon as the screen blanks (311 failed suspends with hwtcon busy).
- **Nickel coexistence:** keep-awake via the FIFO on 4.x, sickel D-Bus as the path for 6.x; the guard that repaints over Nickel.
- **ML:** ExecuTorch with the weight cache, bucketed models, warm-up at start, seq.c fallback.
- **Fonts:** STIX Two Math/Text are already on the device (OFL).

## 6. Order of work

1. ~~Rename the repo, tag the baseline, commit the research into `docs/research/` and `tools/`.~~ Done (this PR).
2. ~~Restructure PR: `git mv` into `core/` and `apps/math/`.~~ Done: same Kobo binary code byte for byte, the pre-move recording replays identically. Apps include core headers as `gfx/canvas.h` (with `-Icore/src`); a curated `core/include/inkapp/` API comes when a second app needs it.
3. Port chess and the launcher from `natif/` onto the core; delete `ecran.c`.
4. Then in parallel: core features (ink API, Nickel layer, ExecuTorch) and app work (math weights conversion, chess, launcher as host).
