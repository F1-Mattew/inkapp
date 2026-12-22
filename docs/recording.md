# Recording a session and replaying it

The app can record what really happens on the Kobo, then the desktop simulator replays it and checks that the app does exactly the same thing. A bug seen on the device becomes reproducible on any computer, and a recorded session becomes a regression test: a refactoring that changes what is drawn is caught at once.

## What is recorded

Everything that crosses `platform.h`, the boundary between the app and the device:

- every input event the app receives (finger, stylus with pressure and tool, buttons, sleep and wake), with the time the app saw it;
- every time the app waited and nothing came (timeouts drive ink flushing and shape snapping);
- every screen refresh: region, mode (`ui`, `fast`, `full`) and a CRC-32 of its pixels;
- the results of background jobs (`platform_job_start`), such as a chess bot's move. A replay does not run the job: it delivers the recorded result, so it stays exact even when the job depends on time or chance;
- a copy of the data folder at the start (progress, settings, notebooks), so the replay starts from the same state;
- the screen size and the date.

The format is plain text, one line per item, described in [`core/src/platform/session.h`](../core/src/platform/session.h). Pixels are not stored, only their checksum. The stylus sends about 250 points a second, so writing costs roughly 10 KB per second of recording; taps and page turns cost almost nothing.

Recording is **off unless you ask for it**. A recording holds your handwriting and your progress: treat it as personal data.

## Recording on the Kobo

Add a second NickelMenu entry (next to the normal one, see [installing.md](installing.md)):

```
menu_item :main :Math Workbook (record) :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/mathbook.sh --record
```

Open the app from that entry and use it normally. When you quit, the session is in `.adds/mathbook/data/sessions/<date-time>/` on the Kobo drive. The file is also saved whenever the app is idle, so a crash loses at most the last moments.

## Recording in the simulator

Any simulator run can be recorded:

```sh
build/host/mathbook --root build/root --data /tmp/d --sim tests/sim/tour.txt --record /tmp/tour-session
```

## Replaying

```sh
make
tests/replay.sh build/host/mathbook path/to/session
```

The replay starts from a temporary copy of `start-data/`, pins the clock and the date to the recorded values, feeds the recorded events, and compares every refresh. It prints the number of refreshes checked and exits with:

- `0`: identical;
- `3`: differences. Each one is listed with its line in `session.rec` (wrong region, wrong mode, different pixels, an extra or a missing refresh), and the screen at the first difference is saved as `replay-first-difference.png`. The final screen is always saved as `replay-end.png`.

`make test` records the simulator tour, replays it, and checks that a corrupted recording is caught.

## Limits

- A replay is exact only with the same app version, fonts, courses and models: they are not stored in the recording. Re-record after a change you mean to make, and keep the old recording to see what changed.
- Inside the handling of one event, the replayed clock stands still. Code that measures time while it works (rather than between events) could behave differently in a replay; a difference report will show it.
- What Nickel draws over the app is not recorded: the platform layer repaints it without the app knowing. Sleep and wake are recorded as the `suspend` and `resume` events the app receives.
- Raw kernel input (before the platform layer decodes it) is not recorded yet. That would let the simulator test `kobo.c` itself. The trace already has every raw input frame (`in` lines, docs/tracing.md).
