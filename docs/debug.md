# The debug version

The programs are the same as in the normal version, started with `--debug`. Nothing to install twice: courses, progress and settings are shared.

| | Normal | Debug |
|---|---|---|
| Math Lab's **Check the tablet** (*Tester la tablette*) | – | on the home screen ([device-test-backlog.md](device-test-backlog.md)) |
| [System trace](tracing.md) (`.adds/inkapp-trace/`) | – | written |
| Tools of `debug-apps.txt` | – | at the end of the inkapp list: **Math Lab (record)** ([recording.md](recording.md)) and **ML compare** ([executorch.md](executorch.md)) |
| The apps' own logs (`data/*.log`) | written | written |

## Starting it

Add this line to `.adds/nm/inkapp`:

```
menu_item :main :inkapp (debug) :cmd_spawn :quiet :exec /mnt/onboard/.adds/inkapp/inkapp.sh --debug
```

The list is then titled **inkapp debug**, and everything started from it is in debug mode. `mathlab.sh` and `chess.sh` take `--debug` too; `--record` implies it.

When something goes wrong in the normal version, there is no trace of it: do it again from **inkapp (debug)**.

## In the code

`apps/launcher/packaging/debug.sh`, read by every start script, sets `INKAPP_DEBUG=1` and `INKAPP_TRACE`. A program asks `debug_on()` (`core/src/util/util.h`). A recorded session remembers it, so that it replays the same way. In the simulator, put `INKAPP_DEBUG=1` before the command.

Anything made for testing rather than for the reader goes behind `debug_on()` or into `debug-apps.txt`. Leaving a file out of the package is not enough: an update never deletes files already on the Kobo.
