# The debug version

The programs are the same as in the normal version, in another mode. Nothing to install twice: courses, progress and settings are shared.

| | Normal | Debug |
|---|---|---|
| Math Lab's **Check the tablet** (*Tester la tablette*) | – | on the home screen ([device-test-backlog.md](device-test-backlog.md)) |
| [System trace](tracing.md) (`.adds/inkapp-trace/`) | – | written |
| Tools of `debug-apps.txt` | – | at the end of the inkapp list: **Math Lab (record)** ([recording.md](recording.md)) and **ML compare** ([executorch.md](executorch.md)) |
| The apps' own logs (`data/*.log`) | written | written |

## Starting it

Tap **Debug mode** (*Mode debug*) at the bottom of the inkapp list. The list comes back titled **inkapp debug**, and everything started from it is in debug mode. It stays on, also after closing inkapp, until you tap the switch again.

The start scripts `inkapp.sh`, `mathlab.sh` and `chess.sh` also take `--debug`, for one run; `--record` implies it.

When something goes wrong in the normal version, there is no trace of it: turn debug mode on and do it again.

## In the code

`apps/launcher/packaging/debug.sh`, read by every start script, looks for `.adds/inkapp/data/debug`, the file the switch creates and deletes, and sets `INKAPP_DEBUG=1` and `INKAPP_TRACE`. A program asks `debug_on()` (`core/src/util/util.h`). A recorded session remembers it, so that it replays the same way. In the simulator, put `INKAPP_DEBUG=1` before the command.

Anything made for testing rather than for the reader goes behind `debug_on()` or into `debug-apps.txt`. Leaving a file out of the package is not enough: an update never deletes files already on the Kobo.
