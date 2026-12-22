# On-device test plan (one run for all pending changes)

Install the package from the last branch (`make package`, or the `kobo-package` artifact of its CI run) into `.adds/mathbook/`, after backing up the current `.adds/mathbook/` folder. Then go through the list in order. Results go in `DEVICE-FACTS.md`.

## 1. Start-up log (`.adds/mathbook/data/mathbook.log`)
- [ ] A line `firmware 4.46.23852, kernel 4.9.77, model id ...390`, and no serial number anywhere in the log.
- [ ] One `input ...` line per device, ending in `grabbed` (touch panel), `held by another process (Nickel)` (`gpio-keys`) or `read only` (`bd71828-pwrkey`). No line for `kx122-accel`.
- [ ] After the first touch: `keep awake: using Nickel's FIFO /tmp/nickel-hardware-status`.

## 2. Normal use (same as before the changes)
- [ ] Home, a course, a lesson, answers, the summary: nothing looks different.
- [ ] Writing with the stylus: ink appears as fast as before.
- [ ] **Colour ink** (choose a colour in the pen menu, write, lift the pen): the soft redraw after lifting must not blink visibly. If it does, report it: it is the one visible change (colour regions now use FULL updates, as KOReader does).
- [ ] Power button: Nickel's sleep screen appears; waking brings the app back on the same card.
- [ ] Leave the app idle past the auto-sleep delay while writing now and then: it must not fall asleep while you work.

## 3. Session recorder
- [ ] Open the app from **Math Workbook (record)**. Use it for 1–2 minutes: a lesson, some writing, a page turn, an eraser stroke.
- [ ] Quit. A folder `.adds/mathbook/data/sessions/<date-time>/` holds `session.rec` and `start-data/`.
- [ ] On the computer: `tests/replay.sh build/host/mathbook <that folder>` prints `0 difference(s)`.

## 4. Échecs and the app list (`make package-apps`, copied to `.adds/inkapp/`)
- [ ] The **inkapp** NickelMenu entry shows the **inkapp** list with Math Workbook and Échecs, both in black (installed).
- [ ] Math Workbook opens from the list; quitting it brings the list back; the close button returns to Nickel.
- [ ] Échecs, **Deux joueurs**: pieces are drawn clearly (white pieces outlined, black pieces solid) on both square colours; tap a piece, its moves show as dots; play a few moves; *Annuler*, *Tourner*.
- [ ] **Contre le bot**, *Difficile*, playing black: the board turns, the bot opens; while it thinks (about 2 s) the screen still answers (*Annuler* stops it). *Expert* thinks up to 10 s.
- [ ] After 12 moves the screen does one clean (flashing) refresh: no ghosting left.
- [ ] Quit and reopen Échecs: **Reprendre la partie** continues the same game.
- [ ] Power button during a game, then wake: the game is still there.
- [ ] `.adds/inkapp/chess/data/chess.log`: no `warn` or `error` line.

## 5. ExecuTorch backend (optional build, `make package ML=executorch`, docs/ml.md)
Install this build of Math Workbook only for this step, then put the normal build back.
- [ ] Run the **ML compare** NickelMenu entry (`ml-compare.sh`), then read `.adds/mathbook/data/ml-compare.txt`:
  - it must end with `both backends agree`;
  - it gives the C and ExecuTorch times for each length, and the peak memory.

  These numbers decide whether ExecuTorch becomes the default. Note them in `DEVICE-FACTS.md`.
- [ ] `mathbook.log` says `math.pte: ExecuTorch backend, inks up to 512 points` (and the same for `text.pte`).
- [ ] Convert a handwritten formula and a line of text: same results as with the normal build.

## 6. Regression check
- [ ] Open the app from the normal entry: progress, notebooks and settings from before the update are all there.

## Second run (after the 22 Dec findings)

Install the new `inkapp` and `mathbook` folders (the `data/` folders stay). Then:

1. **The book bug.** Open inkapp, start Échecs with the stylus, quit, start Math Workbook, quit, close the launcher. Repeat with a finger. Expected: no book opens. In the trace: `input: waited N ms for the stylus/finger to leave` before each `released`, and no `file nickel opened ...epub` line right after.
2. **Échecs.** Play a game against the bot until the end, use Annuler, Tourner, Rejouer. If it crashes, the trace has a `crash` line: send it.
3. **ML compare** from NickelMenu. `data/ml-compare.txt` now names the step and error code if ExecuTorch fails, and a second run tries the program read into memory.
4. **Leave it alone** for a minute after closing the launcher, then connect the cable.

Send back `/mnt/onboard/.adds/inkapp-trace/` (and the usual `data/` folders). The trace holds touch positions and book names: it is read here, never committed.
