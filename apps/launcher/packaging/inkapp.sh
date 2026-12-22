#!/bin/sh
# inkapp on a Kobo: shows "Mes apps", runs the chosen app, and shows the
# list again when the app quits. The close button returns to Nickel.
#   menu_item :main :inkapp :cmd_spawn :quiet :exec /mnt/onboard/.adds/inkapp/inkapp.sh
# The launcher prints the chosen command and exits, so each program has the
# screen and the input devices to itself while it runs.
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$DIR/data"
cd "$DIR" || exit 1
while CMD=$("$DIR/launcher-bin" --root "$DIR" 2>> "$DIR/data/launch.log"); do
	[ -n "$CMD" ] || break
	echo "$(date '+%H:%M:%S') inkapp: $CMD" >> "$DIR/data/launch.log"
	/bin/sh -c "$CMD" >> "$DIR/data/launch.log" 2>&1
done
