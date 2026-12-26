#!/bin/sh
# inkapp on a Kobo: shows the inkapp list, runs the chosen app, and shows the
# list again when the app quits. The close button returns to Nickel.
#   menu_item :main :inkapp :cmd_spawn :quiet :exec /mnt/onboard/.adds/inkapp/inkapp.sh
# The launcher prints the chosen command and exits, so each program has the
# screen and the input devices to itself while it runs.
#
# --debug, or the switch in the list: the debug version (debug.sh).
DIR="$(cd "$(dirname "$0")" && pwd)"
# first starts after an update (apps/sync/packaging/trial.sh)
ADDS="$(dirname "$DIR")" APP=inkapp
[ -f "$DIR/sync/trial.sh" ] && . "$DIR/sync/trial.sh"
mkdir -p "$DIR/data"
cd "$DIR" || exit 1
. "$DIR/debug.sh"
# Nickel's screen, saved by the first program: the apps and the list draw
# over each other, and Nickel's screen comes back only when the list closes
# (no flash of the home screen between two programs).
export INKAPP_CHAIN=/tmp/inkapp-nickel-screen
rm -f "$INKAPP_CHAIN"
# A program that sees a USB cable quits and leaves this file: then stop
# here too, so that nothing of inkapp holds the storage Nickel shares.
export INKAPP_USB_FLAG=/tmp/inkapp-usb
rm -f "$INKAPP_USB_FLAG"
trace "start (parent $PPID)"
while CMD=$("$DIR/launcher-bin" --root "$DIR" 2>> "$DIR/data/launch.log"); do
	[ -n "$CMD" ] || break
	[ -e "$INKAPP_USB_FLAG" ] && break
	if [ "$CMD" = restart ]; then # the switch was used: the list again, in the other version
		trace "debug mode switched"
		unset INKAPP_DEBUG INKAPP_TRACE
		set --
		. "$DIR/debug.sh"
		[ -n "$INKAPP_DEBUG" ] || killall inkapp-traced 2> /dev/null
		continue
	fi
	echo "$(date '+%H:%M:%S') inkapp: $CMD" >> "$DIR/data/launch.log"
	trace "running: $CMD"
	/bin/sh -c "$CMD" >> "$DIR/data/launch.log" 2>&1
	RC=$?
	trace "ended with code $RC: $CMD"
	[ "$RC" -ge 128 ] && echo "$(date '+%H:%M:%S') inkapp: $CMD died of signal $((RC - 128))" >> "$DIR/data/launch.log"
	if [ -e "$INKAPP_USB_FLAG" ]; then
		trace "USB cable: stopping"
		break
	fi
done
rm -f "$INKAPP_CHAIN"
trace "back to Nickel"
