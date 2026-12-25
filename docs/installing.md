# Installing on a Kobo

> The app runs on top of the stock Kobo interface. It needs a way to launch a program: NickelMenu, or a launcher of your own.

1. Build the package (`make package`), or take the zip from the [releases](https://github.com/mathieuduverne/inkapp/releases) when there is one: its `.adds` folder holds `mathlab/` and `inkapp/`.
2. Connect the Kobo over USB and copy the folder to `.adds/mathlab/` on the Kobo drive (`.adds` is a hidden folder at the root).
3. Add a launcher entry.

   **With NickelMenu**, add this line to `.adds/nm/config` (or to any file in `.adds/nm/`):

   ```
   menu_item :main :Math Lab :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathlab/mathlab.sh
   ```

   **With your own launcher**, run `/mnt/onboard/.adds/mathlab/mathlab.sh`.

   To record sessions for debugging, add a second entry that runs `mathlab.sh --record` (see [recording.md](recording.md)).
4. Eject the Kobo and open the app from the menu.

### Coming from Math Workbook

Math Lab replaces Math Workbook but installs beside it. Leave `.adds/mathbook/` where it is:

- the first start of Math Lab copies your progress, settings and scratch work on the full courses from it (`mathlab.sh`; the old folder is only read);
- the inkapp list shows it as **Math Workbook (archive)**, complete with its *From Zero to Linear Regression* course, for as long as the folder is there.

If the folder is ever lost, `git checkout 1a75734 && make package` rebuilds that last version.

## Chess and the app list (inkapp)

`make package-apps` (or the `kobo-inkapp` artifact of a CI run) gives an `inkapp/` folder:

- `inkapp.sh` and `launcher-bin`: the **inkapp** screen (the app list);
- `inkapp-traced`: the system trace's watcher ([tracing.md](tracing.md));
- `apps.txt`: the list it shows;
- `fonts/`: shared by the apps;
- `chess/`: Chess;
- `sync/`: Sync, under the list; its own menu entry can also turn Wi-Fi on, and sending notes needs a key ([sync.md](sync.md));
- `version.txt`: the installed version, which Sync compares with the latest release.

1. Copy the folder to `.adds/inkapp/` on the Kobo drive.
2. Add a NickelMenu entry (`.adds/nm/inkapp`). The `experimental` line names the
   NickelMenu button on Nickel's home screen; only one file in `.adds/nm/` should set it:

   ```
   experimental:menu_main_15505_label:inkapp
   menu_item :main :inkapp :cmd_spawn :quiet :exec /mnt/onboard/.adds/inkapp/inkapp.sh
   ```

   The **inkapp** list shows Math Lab (from its own folder, `.adds/mathlab/`) and Chess. Tap one to open it; when it quits, the list comes back. The close button returns to Nickel. Programs hand the screen straight to each other: Nickel's screen is saved once (`/tmp/inkapp-nickel-screen`, `INKAPP_CHAIN` in `inkapp.sh`) and comes back only when the list closes.

To add an app, add a line `name|icon|description|command` to `apps.txt`. The command runs from `.adds/inkapp/`, and the icon is one character. An app that is not installed is greyed out; start its line with `?` to hide it instead. Chess can also have its own entry (`.../inkapp/chess/chess.sh`, with `--record` to record a session). It saves the game in `.adds/inkapp/chess/data/chess.txt` after every move.

## Using it

The scratch paper works like the Kobo Advanced Notebook:

- **Pen**: tap the pen button again to open its menu: ballpoint, fountain pen, calligraphy, brush or highlighter, five sizes, and the notebook's colours (shown in colour on the Libra Colour). The app remembers your choice.
- **Eraser**: tap the eraser button again to choose *Whole stroke* or *Precise*, or to clear the page. Turning the stylus over uses the eraser you chose.
- **Highlighter**: hold the stylus button while you write.
- **Lasso**: circle some ink, then drag it, resize it with the corner handle, or delete it.
- **Clean shapes**: draw a line, an angle, a triangle, a rectangle or a circle, then keep the pen still on the paper for a moment. The stroke snaps to a clean shape.
- **Scribble** over ink to erase it.
- **Swipe** the paper with a finger to change page.
- The paper starts **below the space kept for the question's hints, answer and solution**, even before they appear, so they never cover what you wrote.
- The **arrow at the top right** folds the question away. Tap it again to bring the question back.
- The **arrow next to the main button** goes back to the previous card, with your answer as you left it.
- **Page-turn buttons**: forward runs the main action (Continue, Next step, Solution), and back goes to the previous card.
- The **power button** (or closing the cover) puts the Kobo to sleep as usual, with its own sleep screen. The app saves everything first. When the Kobo wakes up, you are back on the same card.
- **Leaving a lesson halfway** is fine: open it again and it continues from the card you were on, with your answers and scratch work.

## Files

Everything the app saves lives in `.adds/mathlab/data/`: progress, scratch work and a log. Delete this folder to start from scratch. Keep it when you update the app. When updating, copy `mathlab-bin`, `content/` and `models/` (the handwriting recognition models and word lists, about 3 MB); without `core/models/` the app falls back to its older, less accurate recogniser.

## USB cable

Plugging in a cable quits inkapp (and any inkapp program) within a second
and puts Nickel's screen back, with its "connect" dialog. That is on
purpose: Nickel can share the storage with the computer only if nothing
runs from it. Do not share the storage while an inkapp program runs by some
other route (SSH, a script): files written by the Kobo can be lost.

## Troubleshooting

- **Nothing happens when launching:** read `.adds/mathlab/data/launch.log` and `mathlab.log`.
- **The app freezes:** it quits by itself after 30 seconds. If it doesn't, hold the power button to restart the Kobo.
- **Something of the Kobo interface draws over the app** (a Wi-Fi pop-up, white squares): the app notices it within a second and repaints its own screen. Turning Wi-Fi off (airplane mode) before launching avoids most of these pop-ups. The guard can be switched off with `INKAPP_NO_GUARD=1`; the log says `screen guard: restoring ...` each time it acts.
- **The stylus does something unexpected:** the first input events are written to `mathlab.log` (`input dev... type=... code=...`). Send that file along with your report.
