# Architecture

The code is plain C11 with no dependencies other than FBInk (on the device only) and two single-header stb libraries. Each folder in `src/` is a layer that only depends on the layers above it in this list:

| Layer | Folder | Role |
|-------|--------|------|
| core | `src/core` | Memory, strings, files (atomic writes), time, logging, UTF-8, expression evaluator. |
| gfx | `src/gfx` | `Canvas` (8-bit gray surface), anti-aliased drawing, TrueType fonts with a glyph cache, the TeX-like formula engine (`math.c`), rich text layout (`richtext.c`). |
| ink | `src/ink` | Strokes with pressure, highlighter, stroke eraser, undo/redo, pages, binary ink files, shape recognition (`shape.c`). |
| content | `src/content` | Parser and validator for `course.txt` and `.lesson` files. |
| learn | `src/learn` | Progress file, lesson stars, Leitner scheduling, streak. |
| ui | `src/ui` | Immediate-mode widgets: buttons, icons, stars, progress bars, tap targets. |
| platform | `src/platform` | `platform.h` is the only hardware interface. `kobo/` uses FBInk and evdev. `sim/` is a headless simulator. |
| app | `src/app` | Screens (home, course, lesson, summary), figures and the event loop. |

## Rendering and e-ink refresh

The app keeps two full-screen canvases: `canvas` (what we want to show) and `shown` (what the panel shows).

1. After every change, the current screen is redrawn completely into `canvas`. The code stays simple because there is no invalidation logic.
2. `app_refresh()` compares the two canvases row by row. Changed rows are grouped into bands (bands closer than about 5 mm are merged), and each band is narrowed to its changed columns.
3. Only these rectangles are sent to the panel:
   - `REFRESH_UI` (GL16): clean gray updates without flashing,
   - `REFRESH_FAST` (DU): ink strokes and the instant "pressed" feedback on buttons,
   - `REFRESH_FULL` (GC16 with a flash): at the start of each lesson and every 8 screen changes, to clear ghosting.

Handwriting bypasses the full redraw. Each new segment is drawn into the scratch layer and into `canvas`, and the dirty rectangle is flushed about every 25 ms with `REFRESH_FAST`.

The scratch layer (`Run.layer`) holds the dot grid and the ink of the current page. Screens copy it instead of re-rendering every stroke.

## The formula engine

`math.c` parses a LaTeX subset into a tree (rows, symbols, scripts, fractions, roots, accents, delimiters), lays it out into boxes using the real glyph metrics, and draws it. Spacing between atoms follows TeX classes (ordinary, binary, relation, punctuation), and a leading minus is treated as unary. Fractions are centred on the math axis, and delimiters grow to fit their content. Missing glyphs fall back to DejaVu Sans, which covers the symbols.

## Input on the Kobo

`platform/kobo/kobo.c` opens every touch and button device, grabs them (`EVIOCGRAB`) so that Nickel does not react, and decodes multitouch protocol B:

- The stylus is recognised by `ABS_MT_TOOL_TYPE` (1 = pen, 2 = eraser end, 3 = button held) or by `BTN_TOOL_PEN` / `BTN_TOOL_RUBBER`. As in KOReader, `BTN_STYLUS` (331) means the eraser end and `BTN_STYLUS2` (332) the button, which selects the highlighter.
- The first 300 key and tool events are logged, to diagnose new styluses.
- Palm rejection: while a pen is in contact, and for 400 ms afterwards, fingers are ignored. Once a stylus has been used, fingers no longer write on the paper.
- Coordinates are mapped with FBInk's per-device quirks (axis swap and mirroring) and the current rotation.
- Page-turn buttons map to "next" and "previous". The power button or the sleep cover saves everything and quits.

Safety nets:

- The framebuffer is saved with `fbink_dump` at start and restored at exit, followed by one full refresh.
- A 30-second watchdog (`alarm`) exits if the main loop gets stuck. Exiting releases the input grabs, so the Kobo stays usable.
- Nickel keeps running behind the app and sometimes draws on the screen (Wi-Fi pop-ups, its status bar). The platform keeps a copy of what it showed and, when no input arrived for 0.4 s, samples the framebuffer every 0.7 s. Whatever differs is repainted with a non-flashing refresh. If the framebuffer doesn't match right after the first refresh, the layout is unknown and the guard turns itself off. We do not pause Nickel: its freeze watchdog (`sickel`) can reboot the Kobo when Nickel stops answering.
- If the device went to sleep behind our back (detected as a gap between `CLOCK_BOOTTIME` and `CLOCK_MONOTONIC`), the app saves and quits.

## Files written at runtime

They live in `data/`, next to the binary:

| File | Content |
|------|---------|
| `progress.txt` | Text, one record per line: `lesson <key> <stars> <best> <total>`, `item <key> <box> <due> <seen> <wrong>`, `streak <days> <last_day>`. Unknown lines are ignored. |
| `ink/<course>/<lesson>/<item>.ink` | `MBINK2` binary: pages, then strokes (kind, width), then points (x, y, pressure). `MBINK1` files still load. |
| `mathbook.log` | Log, useful to debug on the device. |

Every file is written atomically (temporary file, `fsync`, `rename`), so a crash or a battery death can't corrupt progress.

## Adding a new item kind

1. Add it to `ItemKind` and to `item_kind_name` in `src/content/content.c`, and validate its fields in `validate_item`.
2. Render it in `panel_content()` and give it a main action in `primary_action()` (`src/app/lesson.c`).
3. Record its outcome with `record_outcome()`.
4. Document it in `docs/content-format.md` and add a test in `tests/test_main.c`.

## Testing

- `make test` runs the unit tests (`tests/test_main.c`), validates all content, and runs the guided simulator tour (`tests/sim/tour.txt`). The tour taps, writes and erases, and checks that progress was saved.
- `make preview` renders every card and reports overflow.
- `make screenshots` updates `docs/screenshots`.
