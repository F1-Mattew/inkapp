# inkapp: a C core for Kobo Libra Colour apps, with on-device ExecuTorch

inkapp is a small C11 library for writing native apps for the **Kobo Libra Colour**. Apps take the screen, the pen and the touch panel from Kobo's own interface (Nickel) while they run, and give everything back when they quit. Nickel keeps running, with no reboot and no firmware change.

The core handles what every e-ink app needs and is hard to get right on this device:

- partial e-ink refreshes and colour;
- stylus input and the ink drawn with it;
- handwriting recognition;
- living beside Nickel: its notifications, sleep and USB.

It also carries **ExecuTorch**, PyTorch's on-device runtime. Networks trained in PyTorch run on the Kobo's CPU, measured at 3.7 to 5.2 times faster than plain C.

Four apps in this repository are built on it: Math Lab, Chess, Sync, and the launcher that lists them.

<p align="center">
  <img src="docs/screenshots/matrix.gif" width="60%" alt="Math Lab: dragging two arrows moves the whole grid of a matrix"><br>
  <sub>Math Lab, recorded in the simulator that comes with the project.</sub>
</p>

<p align="center">
  <img src="docs/screenshots/ink.png" width="30%" alt="Math Lab: a question with handwritten working under it">
  <img src="docs/screenshots/chess.png" width="30%" alt="Chess against the bot">
</p>

**Contributors welcome, with or without a Kobo:** the apps run in a simulator on your computer. See [Help wanted](#help-wanted).

## What the core gives an app

| Area | What you get | Where |
|---|---|---|
| Screen | An 8-bit canvas with a colour plane. `screen_update` sends only the rectangles that changed, with the right waveform: grey (GL16), fast black and white for ink (DU), Kaleido colour (GLRC16), or a flash to clear ghosting. | `core/src/platform/screen.c`, `gfx/canvas.c` |
| Input | The pen (tip, eraser end, side button, pressure), multitouch, palm rejection and the page-turn buttons. Everything is mapped to screen coordinates for the current rotation. | `platform/kobo/kobo.c` |
| Living beside Nickel | The app saves Nickel's screen and grabs the panel at start. It gives the panel back only once the pen has left, so no tap leaks into Nickel. It paints over Nickel's pop-ups, steps aside for sleep and comes back on wake, keeps Nickel's auto-sleep timer honest, and quits within a second when a USB cable is plugged in. | `platform/kobo/kobo.c` |
| Drawing and text | Anti-aliased shapes, TrueType text with a glyph cache, rich text, and a TeX-like formula engine (fractions, roots, sums, integrals, matrices, accents). | `core/src/gfx` |
| Widgets | Immediate-mode buttons, icons and tap targets sized in physical units. | `core/src/ui` |
| Ink | The five Kobo notebook pens and colours, stroke and precise erasers, lasso, shape clean-up, undo and redo, pages, and ink files. | `core/src/ink` |
| Handwriting | Offline recognition of formulas and French or English text, with small networks of about 1.1 MB each. Short answers work best: on writing by other people, a third to a half of the formulas come out exactly right ([figures](docs/recognition.md#accuracy)). | `core/src/recog`, [docs/recognition.md](docs/recognition.md) |
| ML | The same networks through ExecuTorch and XNNPACK, with the plain C network as a fallback. | `core/src/ml`, [docs/executorch.md](docs/executorch.md) |
| Background work | One job in a child process (a chess bot, a recogniser). The screen keeps answering while it runs, and the job can be cancelled. | `platform/job.c` |
| Testing | A headless simulator driven by scripts, with screenshots. The app can record a session on the Kobo and replay it on a computer, checking each refresh. A system trace puts the apps, Nickel and the kernel on one timeline. | `platform/sim`, `session.c`, `trace.c` |

There are no dependencies beyond FBInk (device only) and two stb headers. Each app is one static ARM binary that needs nothing installed on the Kobo.

## ExecuTorch on the Libra Colour

The Libra Colour has a MediaTek MT8113: two Cortex-A53 cores running 32-bit ARMv7 Linux, with no GPU or NPU to use. ExecuTorch runs on it through the XNNPACK backend (NEON kernels).

It took three fixes:

- building the runtime with Zig and musl;
- a patch for musl's `assert`;
- a replacement for cpuinfo's feature detection. Built against musl, cpuinfo found no NEON, so XNNPACK refused to start.

Measured on the device with the real handwriting models:

| Ink | C network | ExecuTorch |
|---|---|---|
| 64 points | 120 ms | 34 ms |
| 250 points | 426 ms | 113 ms |
| 512 points (math) | 870 ms | 236 ms |
| 512 points (text) | 1110 ms | 215 ms |

Both backends give the same answers: the outputs differ by at most 2.3e-5, and the decoded text is identical. Peak memory was 46 MB.

ExecuTorch has a fixed cost of about 25 ms per run, so the C network wins below about 17 points. ExecuTorch is optional (`make package ML=executorch`), and the C network takes over for anything ExecuTorch cannot run.

It runs the recogniser's own line models, and two ready-made networks that read pictures of handwriting ([docs/recognition.md](docs/recognition.md)). Bringing another model needs a small C++ bridge. The page covers how it works, the build, and the limits stated plainly: [docs/executorch.md](docs/executorch.md).

## A minimal app

```c
#include "gfx/font.h"
#include "platform/screen.h"
#include "ui/ui.h"
#include <stdio.h>

enum { ID_COUNT = 1 };

static void render(Screen *s, UI *ui, int taps)
{
	char label[32];
	snprintf(label, sizeof label, "Tapped %d times", taps);
	ui_begin(ui);
	canvas_clear(s->canvas, GRAY_WHITE);
	ui_button(ui, ID_COUNT, rect_make(dp(ui, 100), dp(ui, 300), s->canvas->w - dp(ui, 200), dp(ui, 140)), label, BTN_PRIMARY);
	screen_update(s, REFRESH_UI); /* sends only what changed */
}

int main(int argc, char **argv)
{
	PlatformInfo info;
	if (!fonts_init("fonts") || !platform_init(argc, argv, &info)) return 2;
	Screen s;
	UI     ui   = { 0 };
	int    taps = 0;
	screen_init(&s, &info);
	ui.c = s.canvas, ui.dpi = info.dpi;
	render(&s, &ui, taps);
	for (Event ev; platform_wait_event(&ev, -1) && ev.type != EV_QUIT;) {
		if ((ev.type == EV_PEN_DOWN || ev.type == EV_TOUCH_DOWN) && ui_hit_test(&ui, ev.x, ev.y) == ID_COUNT) render(&s, &ui, ++taps);
		if (ev.type == EV_RESUME) screen_invalidate(&s), render(&s, &ui, taps); /* back from sleep */
	}
	platform_shutdown(); /* Nickel gets its screen and input back */
	return 0;
}
```

The same file builds for the simulator (`sim/sim.c`) or the Kobo (`kobo/kobo.c`); only the platform file changes. `apps/launcher/src/launcher.c`, at about 220 lines, is the smallest real app in the repository. To add an app to the launcher's list, add a line to `apps/launcher/packaging/apps.txt`.

## The apps

- **Math Lab** (`apps/math/`): maths from curves to neural networks, on two sides. Short lessons take one idea and let you move it: drag a curve, the arrows of a matrix or a learning rate, then solve problems that are different every time. When one is too hard, a button opens the full course on that topic. Every question has scratch paper under it, and handwriting turns into formulas or text. English and French. Courses are plain text files ([docs/content-format.md](docs/content-format.md)).
- **Chess** (`apps/chess/`): two players on one Kobo, or against a bot with six levels. The bot thinks in a background job.
- **Sync** (`apps/sync/`): sends your notes and answers to a private GitHub repository of yours over Wi-Fi, and lets you choose, download and install a version of the apps. Off until you set it up ([docs/sync.md](docs/sync.md)). Its network half is written in Go, for HTTPS.
- **The launcher** (`apps/launcher/`): the "inkapp" list, started from a NickelMenu button. Apps hand the screen straight to each other, and Nickel's screen comes back only when the list closes.

## Building

```bash
git clone --recursive https://github.com/mathieuduverne/inkapp.git
```

```bash
cd inkapp && make test
```

`make test` runs the unit tests, the content check, the simulator tours with session replay, and the chess engine tests. No Kobo is needed.

```bash
make package package-apps
```

This cross-compiles with Zig (on the PATH, or `ZIG="python -m ziglang"` after `pip install ziglang`) into `build/kobo/mathlab/` and `build/kobo/inkapp/`. To install, see [docs/installing.md](docs/installing.md). For the toolchain and the ExecuTorch build, see [docs/building.md](docs/building.md) and [docs/executorch.md](docs/executorch.md).

## Supported devices

Development and every device measurement use the **Kobo Libra Colour** (firmware 4.46, 1264×1680 at 300 dpi, Kobo Stylus 2). FBInk provides the screen geometry and touch quirks of other recent Kobos, so they may work. Nothing has been tested on them. On models without a stylus, you write with a finger.

## Help wanted

The maintainer works on the maths courses and on-device inference. Everything else is open:

| You have | You could |
|---|---|
| A Kobo other than the Libra Colour | Try the apps and [report what happens](https://github.com/mathieuduverne/inkapp/issues/new?template=device-report.yml), even if nothing works |
| Some C, no Kobo | Improve Chess or the launcher, or write a new app: the simulator is enough |
| A Libra Colour | Test pull requests on the device |
| Packaging experience | Make installing simpler than copying folders and editing a NickelMenu file |

A bug, an idea or an app you miss: [open an issue](https://github.com/mathieuduverne/inkapp/issues/new/choose). [CONTRIBUTING.md](CONTRIBUTING.md) goes from a clone to a pull request.

## Documentation

| | |
|---|---|
| [architecture.md](docs/architecture.md) | Layers, rendering and refresh, input, how the apps live beside Nickel, files written on the device |
| [executorch.md](docs/executorch.md) | On-device ML: what ExecuTorch is, how it is built in, device measurements, limits |
| [recognition.md](docs/recognition.md) | The handwriting recognisers: models, accuracy, training |
| [ocr-models.md](docs/ocr-models.md) | Ready-made vision models compared on handwriting, and what they would cost |
| [building.md](docs/building.md), [installing.md](docs/installing.md) | Toolchain, packages, NickelMenu entries |
| [sync.md](docs/sync.md) | Sync: setup, what is sent, how updates are installed and undone |
| [debug.md](docs/debug.md), [recording.md](docs/recording.md), [tracing.md](docs/tracing.md) | The debug version; recording a session on the Kobo and replaying it; the system trace |
| [device-test-backlog.md](docs/device-test-backlog.md) | What still has to be checked on the device |
| [content-format.md](docs/content-format.md), [pedagogy.md](docs/pedagogy.md) | Math Lab courses |
| [research/](docs/research/) | Dated device measurements and the original platform research |

## Layout

```
core/           the library: util, gfx, ui, ink, recog, ml, platform (kobo, sim); fonts and models
apps/math/      Math Lab
apps/chess/     Chess (interface, engine, engine tests)
apps/sync/      Sync: the screen (C) and its network helper (Go)
apps/launcher/  the app list and inkapp.sh, which runs the chosen app
tests/          unit tests, simulator scripts, session replay, trace test
tools/          recogniser training (one notebook: seqrec/train.ipynb), trials of ready-made vision models (ocr/), training on one person's hand (personal/), and the ExecuTorch converter and runtime build
third_party/    FBInk, stb
```

Apps include only core headers. `make core` builds the core alone (`libinkapp-core.a`) and fails if it reaches into an app.

## Contributing and licence

Read [CONTRIBUTING.md](CONTRIBUTING.md). The project is GPL-3.0-or-later, because it links [FBInk](https://github.com/NiLuJe/FBInk), which is GPL-3.0. The fonts keep their own licences ([core/assets/fonts/LICENSES.md](core/assets/fonts/LICENSES.md)). The handwriting models are trained on data under CC BY-NC-SA 4.0, for non-commercial use ([core/models/LICENSES.md](core/models/LICENSES.md)). The first full course, in `apps/math/content/courses/school-courses/`, is partly adapted from Sésamath and is under CC BY-SA 2.0 France ([their LICENSE.md](apps/math/content/courses/school-courses/LICENSE.md)).
