# Architecture

The code is plain C11 with no dependencies other than FBInk (on the device only) and two single-header stb libraries. Each folder in `src/` is a layer that only depends on the layers above it in this list:

| Layer | Folder | Role |
|-------|--------|------|
| util | `core/src/util` | Memory, strings, files (atomic writes), time, logging, UTF-8. |
| gfx | `core/src/gfx` | `Canvas` (8-bit gray surface), anti-aliased drawing, TrueType fonts with a glyph cache, the TeX-like formula engine (`math.c`), rich text layout (`richtext.c`). |
| ink | `core/src/ink` | The five Kobo notebook pens, colours, stroke and precise erasers, lasso (select, move, scale, delete), undo/redo, pages, binary ink files, shape recognition (`shape.c`), converted formulas. |
| recog | `core/src/recog` | Handwriting recognition: line models (`seq.c`, `lines.c`; weights and word lists in `core/models/`) for formulas and French/English text, and the older symbol engine (features, small network, stroke grouping, layout to LaTeX) as fallback. See [recognition.md](recognition.md). |
| ml | `core/src/ml` | Optional: the same line network through ExecuTorch (`seq_et.cpp`, the only C++), built with `ML=executorch`. See [executorch.md](executorch.md). |
| content | `apps/math/src/content` | Parser and validator for `course.txt` and `.lesson` files. |
| lab | `apps/math/src/lab` | Interactive exercises: the kit (`lab.c`), plots (`plot.c`) the small network that some labs train on the spot (`net.c`) and one file of labs per part of the programme. Knows nothing of lessons or progress. |
| learn | `apps/math/src/learn` | Progress file, lesson stars, Leitner scheduling, streak; the level reached in each lab (`mastery.c`). |
| ui | `core/src/ui` | Immediate-mode widgets: buttons, icons, stars, progress bars, tap targets. |
| platform | `core/src/platform` | `platform.h` is the only hardware interface. `kobo/` uses FBInk and evdev. `sim/` is a headless simulator. `session.c` records what crosses that interface, and the simulator replays it ([recording.md](recording.md)). `job.c` runs one background job in a child process (a chess bot, say) and delivers its result as an `EV_JOB` event. `trace.c` writes the system trace, and `kobo/traced.c` (`inkapp-traced`) watches Nickel and the rest of the device beside the apps ([tracing.md](tracing.md)), both only in the [debug version](debug.md). |
| app | `apps/math/src/app` | Screens (home, course, lesson, summary), figures and the event loop. |
| expr | `apps/math/src/expr` | Expression evaluator for answers and plots. |

`platform/screen.c` is the screen helper apps other than Math Lab use: draw everything into a canvas, then `screen_update` sends only the bands that changed.

util, gfx, ink, recog, ui and platform form the **core** (`core/`), shared by every app; `make core` builds them alone as `libinkapp-core.a` and fails if the core includes app code. content, lab, learn, app and expr belong to Math Lab (`apps/math/`).

Two more apps use the core:

- **Chess** (`apps/chess/`) adds its own engine (`engine.c`: rules, search, six bot levels). The bot thinks in a background job, so the screen keeps answering and *Undo* can stop it. Its moves are recorded with the session, so a game against the bot replays exactly.
- **The launcher** (`apps/launcher/`) shows `apps.txt` and prints the chosen command. `inkapp.sh` runs that command, then shows the list again. Only one program holds the screen and the input devices at a time.

Both link the core without the recogniser.

## Rendering and e-ink refresh

The app keeps two full-screen canvases: `canvas` (what we want to show) and `shown` (what the panel shows).

1. After every change, the current screen is redrawn completely into `canvas`. The code stays simple because there is no invalidation logic.
2. `app_refresh()` compares the two canvases row by row. Changed rows are grouped into bands (bands closer than about 5 mm are merged), and each band is narrowed to its changed columns.
3. Only these rectangles are sent to the panel:
   - `REFRESH_UI` (GL16): clean gray updates without flashing,
   - `REFRESH_FAST` (DU): ink strokes and the instant "pressed" feedback on buttons,
   - `REFRESH_FULL` (GC16 with a flash): at the start of each lesson and every 8 screen changes, to clear ghosting.

Handwriting bypasses the full redraw. Each new segment is drawn into the scratch layer and into `canvas`, and the dirty rectangle is flushed about every 25 ms with `REFRESH_FAST`.

DU draws black and white only, and leaves a pixel as it was when asked for gray. Sent as it is, a picture with grays falls apart when it moves: gray lines never appear, letters lose their soft edges, and the old picture shows through. So a fast refresh sends what DU can show (`canvas_show_fast`): each pixel that changes becomes black or white, gray areas and lines become dots, and pixels that do not change keep their gray. The result goes into `shown`, which stays true to the panel, so the next normal refresh finds the missing grays like any other change. The simulator's screen follows the same rule, and a unit test drags every lab on it.

Fresh pen ink is the exception: it is sent as drawn, and `ink_debt` collects it to go out with GL16 once the pen has rested for 0.6 s, so writing stays fast.

The scratch layer (`Run.layer`) holds the dot grid and the ink of the current page. Screens copy it instead of re-rendering every stroke.

**Colour.** Canvases are grayscale, plus a `tint` plane: a byte per pixel that names a colour from `gfx/palette.c` (the Kobo notebook's pen and highlighter colours). Grayscale screens show the gray value, which is the colour's luminance. On the Kaleido panel of the Libra Colour, rectangles that contain tinted pixels are sent as RGB and refreshed with the colour waveforms (GLRC16, or GCC16 for full refreshes). While writing, colour ink goes out with the fast DU waveform. When the pen lifts, the stroke is sent again with a colour waveform.

**The notebook** (`app/notebook.c`) holds the tools, menus, lasso and gestures of the scratch paper. Their values (pen sizes in mm, colours, eraser radius, how the stylus buttons behave) come from the Kobo Advanced Notebook in firmware 4.46, so the paper feels the same as the notebook people already know.

## Interactive exercises

A **lab** (`lab/lab.h`) is one kind of problem: "put your curve on the dashed one". A problem is a lab, a level and a seed. The same three always give the same problem, so there is no list of exercises to run out of, and a recorded session replays exactly. The seed comes from the card, the date and the number of answers given so far.

What the learner sets is a few numbers (`p[]`), changed by dragging a handle in the view or with the −/+ buttons under it. A lab makes the problem (`make`), draws it (`draw`), says how far the answer is (`error`, at most 1 when accepted) and knows a right one (`solve`). Some labs have cells to fill in instead (`cells`): each one is a number typed on the keypad, empty until then, and only the wrong ones are crossed out. `app/labcard.c` does the rest: tries, hints, "Another one", and the way to the full course.

While something is dragged, only the view is redrawn and sent, at most every 260 ms (what a DU refresh takes: sooner, the old positions trail behind), in black and white; the grays come when the pen lifts. The −/+ buttons do everything a drag can do to an exact value. The pen takes the nearest handle; when it comes down between two, it takes the one on the side it goes.

To add a lab: write a `LabDef` in the file of its part, declare it in `labs.h` and list it in `LABS[]`. The unit tests then try it at every level over 1000 seeds: the problem never starts solved, its solution is accepted, other problems' solutions rarely are, and its handles can be reached.

## The formula engine

`math.c` parses a LaTeX subset into a tree (rows, symbols, scripts, fractions, roots, accents, delimiters, matrices), lays it out into boxes using the real glyph metrics, and draws it. Spacing between atoms follows TeX classes (ordinary, binary, relation, punctuation), and a leading minus is treated as unary. Fractions are centred on the math axis, and delimiters grow to fit their content. Missing glyphs fall back to DejaVu Sans, which covers the symbols.

## Display on the Kobo

Grayscale refreshes use GL16 (GC16 when flashing) and ink uses DU. Regions with colour use the Kaleido waveforms, GLRC16 (GCC16 when flashing), always sent as FULL updates as FBInk and KOReader require on MediaTek Kobos; GLRC16 itself does not flash. At start the log records the firmware version, kernel and model id from `.kobo/version` (never the serial number), so a log taken after a firmware update says what changed.

## Input on the Kobo

`platform/kobo/kobo.c` opens every touch and button device and grabs them (`EVIOCGRAB`) so that Nickel does not react, except the power button, which is only read: Nickel needs it to put the device to sleep. On firmware 4.46 Nickel already holds the page and power buttons exclusively, so the app does not receive them (each grab is logged as grabbed, read only, or held by another process). It decodes multitouch protocol B:

- The stylus is recognised by `ABS_MT_TOOL_TYPE` (1 = pen, 2 = eraser end, 3 = button held) or by `BTN_TOOL_PEN` / `BTN_TOOL_RUBBER`. As in KOReader, `BTN_STYLUS` (331) means the eraser end and `BTN_STYLUS2` (332) the button, which selects the highlighter.
- The first 300 key and tool events are logged, to diagnose new styluses.
- Palm rejection: while a pen is in contact, and for 400 ms afterwards, fingers are ignored. Once a stylus has been used, fingers no longer write on the paper.
- Coordinates are mapped with FBInk's per-device quirks (axis swap and mirroring) and the current rotation.
- Page-turn buttons map to "next" and "previous".

Safety nets:

- **Start.** The app grabs the panel at once, so a pen still hovering after the NickelMenu tap does not reach Nickel. It then waits until Nickel has stopped drawing (the framebuffer unchanged for 250 ms, at most 1.5 s), saves Nickel's screen with `fbink_dump`, and flashes the panel white once. Without the flash, the e-ink would keep a faint shadow of Nickel's menu.
- **Quit.** Nickel's screen comes back first. The grab is released only once the pen has left the panel (at most 2 s), so the tap that closed the app does not land in Nickel.
- **Between apps.** Inside the inkapp list (`INKAPP_CHAIN`), Nickel's screen is saved once to `/tmp/inkapp-nickel-screen`. Programs hand over to each other without restoring it, and each one flashes white before its first frame. Nickel's screen comes back only when the list closes.
- **USB.** When a power supply comes online (a cable is plugged in), the app saves and quits within a second, and `inkapp.sh` stops. Nickel can then share the storage cleanly.
- A 30-second watchdog (`alarm`) exits if the main loop gets stuck. Exiting releases the input grabs, so the Kobo stays usable.
- Nickel keeps running behind the app and sometimes draws on the screen (Wi-Fi pop-ups, its status bar). The platform keeps a copy of what it showed and, when no input arrived for 0.4 s, samples the framebuffer every 0.7 s. Whatever differs is repainted with a non-flashing refresh. If the framebuffer doesn't match right after the first refresh, the layout is unknown and the guard turns itself off. We do not pause Nickel: its freeze watchdog (`sickel`) can reboot the Kobo when Nickel stops answering.
- **Sleep stays Nickel's job.** Nickel keeps the power button and its auto-sleep timer. When the guard sees most of the screen change at once, that is Nickel's sleep screen: the guard leaves it alone, and the app saves everything (`EV_SUSPEND`). The same happens if a power or sleep-cover key reaches us, or just before auto-sleep (below). Two seconds after the sleep screen is up, the app keeps a sample of it. While asleep, the device wakes up for a moment about every 80 s with the screen off ("dark" wake-ups, seen in the logs as clock jumps); these are only logged. The app comes back on the same card (`EV_RESUME`) when the screen moves away from the sampled sleep screen (Nickel redraws on a real wake), or on a touch. Nickel also suspends the CPU for a few seconds at a time when idle ("light suspend"), which is only logged too. Log lines carry the time of day.
- **Nickel's auto-sleep.** Nickel sleeps after `AutoSleepMinutes` without input it has seen (`PowerManager::timeLastUsed`, checked in `N3PowerWorkflowManager::pollBattery`). Our input grab hides the learner's activity, so, at most once a minute and only after real input, the app writes `ntp` to Nickel's hardware FIFO `/tmp/nickel-hardware-status` (or `/run/kobo/udev/fifo` where later firmware puts it; the log names the one used). Nickel answers with a `TimeEvent`, which resets that time. `INKAPP_NO_KEEPAWAKE=1` turns it off. The app also reads `AutoSleepMinutes` from `Kobo eReader.conf` and counts from its last poke: 20 s before Nickel's timer runs out, it steps aside (guard off, everything saved). So when Nickel draws its sleep screen just before suspending, nothing paints the app back over it.

## Files written at runtime

They live in `data/`, next to the binary:

| File | Content |
|------|---------|
| `progress.txt` | Text, one record per line: `lesson <key> <stars> <best> <total>`, `item <key> <box> <due> <seen> <wrong>`, `streak <days> <last_day>`. Unknown lines are ignored. The last line is a check sum; `progress.txt.bak`, the file of an earlier day, is read when it is wrong. |
| `ink/<course>/<lesson>/<item>.ink` | `MBINK4` binary: pages, then strokes (pen, colour, width, and the LaTeX of converted formulas), then points (x, y, pressure). `MBINK1` to `MBINK3` files still load. |
| `mastery.txt` | The level reached in each lab: `lab <id> <level> <streak> <misses> <tries>`. |
| `attempts.log` | One line per answer of the tablet check (`ask=<card> answer=<letter> "<text>"`), and one per answer checked in a lab: time, lab, level, seed, try, right or not, distance to the answer, milliseconds, moves, hints, card. Made to find what is too easy, too hard or too slow. Exercises other than labs have one line each when they end (`item=<card> kind= right= misses= hints=`). It leaves the Kobo only if its owner sets up [Sync](sync.md), and recorded sessions leave it out. |
| `runs/<course>/<lesson>.txt` | Where you are in an unfinished lesson: the card, and each visited card's answer, hints and attempts (and the problem, for a lab). Written on every card change and answer, deleted when the lesson ends. Opening the lesson again continues from there. |
| `notebook.txt` | The notebook settings: tool, pen, size of each pen, colours, eraser mode. |
| `mathlab.log` | Log, useful to debug on the device. |

Every file but the logs is written atomically (temporary file, `fsync`, `rename`), so a crash or a battery death can't corrupt progress. The storage itself can still give back damaged files (`research/DEVICE-FACTS.md`, parts 9 and 13), hence the check sum and the backup.

## Adding a new item kind

1. Add it to `ItemKind` and to `item_kind_name` in `apps/math/src/content/content.c`, and validate its fields in `validate_item`.
2. Render it in `panel_content()` and give it a main action in `primary_action()` (`apps/math/src/app/lesson.c`).
3. Record its outcome with `lesson_outcome()`.
4. Document it in `docs/content-format.md` and add a test in `tests/test_main.c`.

## Testing

- `make test` runs the unit tests (`tests/test_main.c`), validates all content, and runs the guided simulator tour (`tests/sim/tour.txt`). The tour taps, writes and erases, and checks that progress was saved.
- `make preview` renders every card and reports overflow. `build/host/mathlab --root build/root --data /tmp/x --only COURSE-ID --preview DIR` renders one course, and `--only COURSE-ID/LESSON-ID` one lesson.
- `make screenshots` updates `docs/screenshots`.
