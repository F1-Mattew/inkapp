# System trace

In the [debug version](debug.md), one file holds everything that happens on the
Kobo while inkapp programs run, and for a minute after:

```
/mnt/onboard/.adds/inkapp-trace/trace.log      (then trace.1.log, 16 MB each)
```

It answers "what exactly happened?" after a test session: which tap went
to which program, what Nickel did behind the app, when the screen changed,
what crashed and where.

## Who writes it

| Writer | What |
|---|---|
| each app (`core/src/platform/trace.c`, `kobo.c`, `session.c`) | `app` start (command line) and end, `log` (every log line), `in` (every raw input frame from the devices it grabbed), `input` (grab, release), `ev` (each event the app received), `present` (each refresh), `crash` (signal, fault address, pc, lr, code addresses on the stack) |
| `inkapp-traced` (`core/src/platform/kobo/traced.c`) | `in` (input nobody grabbed: **Nickel gets it**), `file` (files Nickel opens and closes, such as a book; changes to `KoboReader.sqlite`, its `-wal`, `Kobo eReader.conf`: size and time only), `screen` (framebuffer changes, wherever they come from), `proc` (processes starting, `exec`, ending), `nickel` (pid, CPU when busy, stopped state), `kernel` (`/dev/kmsg`), `syslog` (the system log, `logread -f`: Nickel and the other Kobo programs write there; only lines written after the watcher started), `power` (suspend, battery, charger), `sys` (front light, Wi-Fi, memory) |
| `inkapp.sh` | `script` lines: which app runs, its exit code (≥ 128: killed by a signal) |

Each line starts with the local time to the millisecond, `b=` seconds since
boot (sleep included, the same clock for every writer), the program and its
pid:

```
2026-12-22 18:29:49.120 b=8123.456 launcher[3998] ev pen-down 640,512 p=1 tool=1
2026-12-22 18:29:49.131 b=8123.467 launcher[3998] log info input: waited 212 ms for the stylus/finger to leave before giving the panel back
2026-12-22 18:29:49.140 b=8123.476 launcher[3998] input released 3 device(s)
2026-12-22 18:29:49.300 b=8123.636 traced[3990] in d1 SLOT=0 ID=-1 (not grabbed: Nickel gets it)
2026-12-22 18:29:52.002 b=8126.338 traced[3990] file nickel opened /mnt/onboard/Books/....kepub.epub
```

Raw input tokens: `ID` tracking id (-1 = contact gone), `MX`/`MY` panel
position, `MP` pressure (0 with an `ID` = stylus hovering), `TOOL` (1 =
stylus), `keyN`/`absN` for codes without a name.

## Starting the watcher

In the debug version, the launch scripts start `inkapp-traced` in the background (`debug.sh`). One runs at a
time (`/tmp/inkapp-traced.lock`). It stays while a process whose command
line contains `/.adds/inkapp/`, `/.adds/mathlab/` or `/.adds/mathbook/`
(the archived Math Workbook) exists, then 60 s more
(`--tail`, counted in real time: sleep included). It stops at once when a
cable is plugged in (a charger `online` value changes to non-zero) or when
Nickel closes `KoboReader.sqlite` (it does so only to share the storage).

**Nothing of inkapp may hold the storage when Nickel shares it.** A watcher
still running at that moment (test 2, before this rule) left the Kobo and
the computer both writing to the storage: every file the Kobo wrote
afterwards, Nickel's settings included, came back as stale disk blocks
(`docs/research/DEVICE-FACTS.md`, part 9). Every inkapp program therefore
quits when a cable is plugged in, and ML compare runs from a copy in `/tmp`.

## Privacy

The trace holds touch and stylus positions (handwriting can be rebuilt from
it), the names of the books Nickel opens, the command lines of running
programs and whatever Nickel writes to the system log. It stays on the Kobo; do not commit it. The normal version does not write it.

## Crashes

The Kobo binaries are built with symbols (`file build/kobo/chess-bin` says
"with debug_info, not stripped") and are not position independent, so the
addresses in a `crash` line map straight to source lines:

```bash
addr2line -f -e build/kobo/chess-bin 0x6b1ec 0x635f4
```

Use the binary of the same commit as the one on the device.

## In the simulator

`INKAPP_TRACE=FILE build/host/chess ...` writes the app's side (no raw
input: the simulator has none). `tests/run_trace.sh` checks both writers.
