# Contributing

Thanks for helping! Everything in this repository is in English: code, comments, docs and course content.

## Your first change, without a Kobo

You need git, `make`, gcc or clang, and [Go](https://go.dev/dl/) 1.26 or newer (for Sync only), on Linux.

```bash
git clone --recursive https://github.com/mathieuduverne/inkapp.git
```

```bash
cd inkapp && make -j4 test
```

The tests run Chess and the launcher in the simulator and leave their screens in `build/shots-apps/`. Then:

1. Pick something you would like to fix or add. [Open an issue](https://github.com/mathieuduverne/inkapp/issues/new/choose) to say what you are on, or take one that is already there.
2. Change the code. To see a screen, add a `shot NAME` line to a script in `tests/sim/`; the commands are listed in [docs/building.md](docs/building.md).
3. Run `make -j4 test` again and open a pull request, with a screenshot if the screen changed.

No Kobo? Say so in the pull request, and someone who has one will try it. For a larger change, such as a new app, open an issue first.

## Where things are

| Area | Folder | Kobo needed? |
|---|---|---|
| Chess | `apps/chess/` | No |
| The app list | `apps/launcher/` | No |
| A new app | `apps/<name>/`, starting from the [minimal app](README.md#a-minimal-app) | No |
| Simulator, tests, CI | `core/src/platform/sim/`, `tests/`, `.github/` | No |
| Installing and packaging | `apps/*/packaging/`, `docs/installing.md` | To check it |
| Other Kobo models | `core/src/platform/kobo/` | Yes |

The maintainer is working on the maths courses and on-device inference (`core/src/ml/`, `core/src/recog/`). Please open an issue before starting there.

## Adding or improving a course (no C needed)

1. Read [docs/content-format.md](docs/content-format.md) and [docs/pedagogy.md](docs/pedagogy.md).
2. Create `apps/math/content/courses/<your-course>/course.txt` and its `.lesson` files, or edit an existing lesson.
3. Run `make check` (it must report 0 errors) and `make preview` (look at the PNGs in `build/preview/`).
4. Open a pull request with a short description of who the course is for.

Never change the `id:` of a published course, lesson or item: saved progress refers to these ids.

## Changing the code

- Use C11 with no new dependencies (the network helper of Sync, in Go, is the one exception). The device build must stay static and small.
- Respect the layers described in [docs/architecture.md](docs/architecture.md). Only `core/src/platform/` may touch hardware.
- Keep e-ink in mind. Avoid animations and flashing. Use the gray levels defined in `canvas.h` and tap targets of at least 9 mm (`dp(ui, 104)`).
- Math Lab's interface strings go in `apps/math/src/app/strings.c`.
- Formatting: tabs, braces on the same line, and a short comment at the top of each file explaining its role.
- Before opening a pull request, run `make test`. If you touched the Kobo code, also run `make kobo`.

## Reporting a problem on a device

Please include your Kobo model and firmware version, and the app's log (`.adds/mathlab/data/mathlab.log`, or `data/*.log` beside the app). The system trace (`.adds/inkapp-trace/trace.log`, written by the [debug version](docs/debug.md)) shows what happened around the problem. Read it before sharing: it names the books you opened.
