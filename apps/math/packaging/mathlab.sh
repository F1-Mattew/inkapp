#!/bin/sh
# Launch Math Lab on a Kobo, on top of the stock interface (Nickel).
# Call this script from your launcher or from a NickelMenu entry:
#   menu_item :main :Math Lab :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathlab/mathlab.sh
# --debug starts the debug version (inkapp/debug.sh). --record does too, and
# records the session (input, screen refreshes) for replay in the simulator:
# recordings go to data/sessions/<date-time>/ and hold your handwriting.
#
# Nickel keeps running: pausing it would let its freeze watchdog reboot the
# Kobo. Instead the app repaints whatever Nickel draws over it.
DIR="$(cd "$(dirname "$0")" && pwd)"
# first starts after an update (apps/sync/packaging/trial.sh)
ADDS="$(dirname "$DIR")" APP=mathlab
[ -f "$ADDS/inkapp/sync/trial.sh" ] && . "$ADDS/inkapp/sync/trial.sh"
mkdir -p "$DIR/data"
# First start: take over the progress and settings of Math Workbook, the app
# Math Lab replaces, if it is still in .adds/mathbook. It is only read: it
# stays there, complete, as an archive. Its "road-to-regression" course is
# not part of Math Lab, so those lines are left out.
OLD="$DIR/../mathbook/data"
if [ ! -e "$DIR/data/progress.txt" ] && [ -e "$OLD/progress.txt" ]; then
	grep -v ' road-to-regression/' "$OLD/progress.txt" > "$DIR/data/progress.txt"
	for F in settings.txt notebook.txt; do
		[ -e "$OLD/$F" ] && cp "$OLD/$F" "$DIR/data/"
	done
	for D in ink runs; do
		[ -d "$OLD/$D/school-courses" ] && mkdir -p "$DIR/data/$D" && cp -R "$OLD/$D/school-courses" "$DIR/data/$D/"
	done
	echo "$(date '+%Y-%m-%d %H:%M:%S') progress imported from Math Workbook" >> "$DIR/data/launch.log"
fi
[ -f "$ADDS/inkapp/debug.sh" ] && . "$ADDS/inkapp/debug.sh"
if [ "$1" = "--record" ]; then
	exec "$DIR/mathlab-bin" --root "$DIR" --record "$DIR/data/sessions/$(date +%Y%m%d-%H%M%S)" >> "$DIR/data/launch.log" 2>&1
fi
exec "$DIR/mathlab-bin" --root "$DIR" >> "$DIR/data/launch.log" 2>&1
