#!/bin/sh
# Launch Math Workbook on a Kobo, on top of the stock interface (Nickel).
# Call this script from your launcher or from a NickelMenu entry:
#   menu_item :main :Math Workbook :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/mathbook.sh
#
# Nickel keeps running: pausing it would let its freeze watchdog reboot the
# Kobo. Instead the app repaints whatever Nickel draws over it.
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$DIR/data"
exec "$DIR/mathbook-bin" --root "$DIR" >> "$DIR/data/launch.log" 2>&1
