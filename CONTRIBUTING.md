# Contributing

Thanks for helping! Everything in this repository is in English: code, comments, docs and course content.

## Adding or improving a course (no C needed)

1. Read [docs/content-format.md](docs/content-format.md) and [docs/pedagogy.md](docs/pedagogy.md).
2. Create `apps/math/content/courses/<your-course>/course.txt` and its `.lesson` files, or edit an existing lesson.
3. Run `make check` (it must report 0 errors) and `make preview` (look at the PNGs in `build/preview/`).
4. Open a pull request with a short description of who the course is for.

Never change the `id:` of a published course, lesson or item: saved progress refers to these ids.

## Changing the code

- Use C11 with no new dependencies. The device build must stay static and small.
- Respect the layers described in [docs/architecture.md](docs/architecture.md). Only `core/src/platform/` may touch hardware.
- Keep e-ink in mind. Avoid animations and flashing. Use the gray levels defined in `canvas.h` and tap targets of at least 9 mm (`dp(ui, 104)`).
- Math Workbook's interface strings go in `apps/math/src/app/strings.c`.
- Formatting: tabs, braces on the same line, and a short comment at the top of each file explaining its role.
- Before opening a pull request, run `make test`. If you touched the Kobo code, also run `make kobo`.

## Reporting a problem on a device

Please include your Kobo model and firmware version, and the app's log (`.adds/mathbook/data/mathbook.log`, or `data/*.log` beside the app). The system trace (`.adds/inkapp-trace/trace.log`, see [docs/tracing.md](docs/tracing.md)) shows what happened around the problem. Read it before sharing: it names the books you opened.
