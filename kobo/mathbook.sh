#!/bin/sh
# Launch Math Workbook on a Kobo, on top of the stock interface (Nickel).
# Call this script from your launcher or from a NickelMenu entry:
#   menu_item :main :Math Workbook :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/mathbook.sh
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$DIR/data"

# Optional: pause Nickel while the app runs, so that it cannot draw over us
# (its clock, pop-ups). It is always resumed afterwards, even if the app crashes.
if [ "${MATHBOOK_PAUSE_NICKEL:-0}" = "1" ]; then
	killall -STOP nickel 2>/dev/null
fi

"$DIR/mathbook-bin" --root "$DIR" >> "$DIR/data/launch.log" 2>&1
status=$?

if [ "${MATHBOOK_PAUSE_NICKEL:-0}" = "1" ]; then
	killall -CONT nickel 2>/dev/null
fi
exit $status
