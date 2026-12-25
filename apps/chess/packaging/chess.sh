#!/bin/sh
# Start Chess on a Kobo. Run from inkapp.sh (the launcher), or alone:
#   menu_item :main :Chess :cmd_spawn :quiet :exec /mnt/onboard/.adds/inkapp/chess/chess.sh
# --record records the session (docs/recording.md) into chess/data/sessions/.
DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$DIR")" # fonts are shared: ROOT/fonts
# first starts after an update (apps/sync/packaging/trial.sh)
ADDS="$(dirname "$ROOT")" APP=chess
[ -f "$ROOT/sync/trial.sh" ] && . "$ROOT/sync/trial.sh"
mkdir -p "$DIR/data"
# System trace (see ../inkapp.sh); already running when started from inkapp.sh
export INKAPP_TRACE="${INKAPP_TRACE:-/mnt/onboard/.adds/inkapp-trace/trace.log}"
if [ "$INKAPP_TRACE" != off ] && [ -x "$ROOT/inkapp-traced" ]; then
	mkdir -p "$(dirname "$INKAPP_TRACE")"
	"$ROOT/inkapp-traced" > /dev/null 2>&1 &
fi
if [ "$1" = "--record" ]; then
	exec "$DIR/chess-bin" --root "$ROOT" --data "$DIR/data" --record "$DIR/data/sessions/$(date +%Y%m%d-%H%M%S)" >> "$DIR/data/launch.log" 2>&1
fi
exec "$DIR/chess-bin" --root "$ROOT" --data "$DIR/data" >> "$DIR/data/launch.log" 2>&1
