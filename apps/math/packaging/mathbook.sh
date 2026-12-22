#!/bin/sh
# Launch Math Workbook on a Kobo, on top of the stock interface (Nickel).
# Call this script from your launcher or from a NickelMenu entry:
#   menu_item :main :Math Workbook :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/mathbook.sh
# To record the session (input, screen refreshes) for replay in the simulator:
#   menu_item :main :Math Workbook (record) :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/mathbook.sh --record
# Recordings go to data/sessions/<date-time>/ and hold your handwriting.
#
# Nickel keeps running: pausing it would let its freeze watchdog reboot the
# Kobo. Instead the app repaints whatever Nickel draws over it.
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$DIR/data"
# System trace (see inkapp.sh): one file for every inkapp program, written
# by the app and by inkapp-traced, which also follows Nickel. INKAPP_TRACE=off
# turns it off.
export INKAPP_TRACE="${INKAPP_TRACE:-/mnt/onboard/.adds/inkapp-trace/trace.log}"
if [ "$INKAPP_TRACE" != off ] && [ -x "$DIR/inkapp-traced" ]; then
	mkdir -p "$(dirname "$INKAPP_TRACE")"
	"$DIR/inkapp-traced" > /dev/null 2>&1 &
fi
if [ "$1" = "--record" ]; then
	exec "$DIR/mathbook-bin" --root "$DIR" --record "$DIR/data/sessions/$(date +%Y%m%d-%H%M%S)" >> "$DIR/data/launch.log" 2>&1
fi
exec "$DIR/mathbook-bin" --root "$DIR" >> "$DIR/data/launch.log" 2>&1
