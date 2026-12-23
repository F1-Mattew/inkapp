#!/bin/sh
# The system trace (core/src/platform/trace.h): the apps write their side,
# inkapp-traced the rest, both into one file.
# usage: tests/run_trace.sh
set -e
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
ROOT=build/root-trace
mkdir -p "$ROOT" "$TMP/onboard/.kobo"
ln -sfn ../../core/assets/fonts "$ROOT/fonts"
T="$TMP/trace.log"

# a stand-in for busybox logread -f: the old buffer at once, then a new line
mkdir -p "$TMP/bin"
printf '#!/bin/sh\necho "Dec 22 old line 1"\necho "Dec 22 old line 2"\nsleep 1\necho "Dec 22 nickel: new line"\nsleep 5\n' > "$TMP/bin/logread"
chmod +x "$TMP/bin/logread"
# the watcher: follows a process, sees a file Nickel would write, stops after the tail
( sleep 1; echo x > "$TMP/onboard/.kobo/KoboReader.sqlite-wal"; exec sleep 2 ) &
PATH="$TMP/bin:$PATH" build/host/inkapp-traced --trace "$T" --onboard "$TMP/onboard" --lock "$TMP/lock" --while "sleep 2" --tail 2
grep -q "old line" "$T" && { cat "$T"; echo "trace: old syslog lines copied"; exit 1; }
for want in "traced start" "syslog following the system log (2 older" "syslog Dec 22 nickel: new line" "KoboReader.sqlite-wal created" "proc exec .* sleep 2" "no inkapp program for 2 s: stopping"; do
	grep -q "$want" "$T" || { cat "$T"; echo "trace: missing '$want'"; exit 1; }
done
# plugging in a computer (charger "online" 0 -> 2, as on the Libra Colour)
# stops the watcher at once, even while an inkapp program still runs
mkdir -p "$TMP/sys/class/power_supply/ac"
echo 0 > "$TMP/sys/class/power_supply/ac/online"
( sleep 1; echo 2 > "$TMP/sys/class/power_supply/ac/online" ) &
: > "$T.usb"
START=$(date +%s)
INKAPP_SYSFS="$TMP/sys" PATH="$TMP/bin:$PATH" build/host/inkapp-traced --trace "$T.usb" --onboard "$TMP/onboard" --lock "$TMP/lock" --while "sleep 30" --tail 60 &
WP=$!
(cd "$TMP/onboard" && exec sleep 30) &
SP=$!
wait $WP
kill $SP 2> /dev/null || true
[ $(($(date +%s) - START)) -le 5 ] || { cat "$T.usb"; echo "trace: the watcher did not stop on the cable"; exit 1; }
grep -q "a cable was plugged in: stopping" "$T.usb" || { cat "$T.usb"; echo "trace: no cable line"; exit 1; }
grep -q "storage sleep\[[0-9]*\] uses it" "$T.usb" || { cat "$T.usb"; echo "trace: a program using the storage is not named"; exit 1; }
# a second watcher with the same lock exits at once (one at a time)
flock "$TMP/lock" build/host/inkapp-traced --trace "$T" --lock "$TMP/lock" --for 5 || true

# an app: its log lines, the events it received and its refreshes
printf 'tap 632 490\n' > "$TMP/s.txt"
INKAPP_TRACE="$T" build/host/chess --root "$ROOT" --data "$TMP/chess" --sim "$TMP/s.txt" 2>/dev/null
for want in "chess\[[0-9]*\] app start" "chess\[[0-9]*\] log info" "chess\[[0-9]*\] ev touch-down 632,490" "chess\[[0-9]*\] present 0,0 1264x1680"; do
	grep -q "$want" "$T" || { cat "$T"; echo "trace: missing '$want'"; exit 1; }
done
# every line starts with the date, the time to the millisecond and the time since boot
BAD=$(grep -vc '^20[0-9-]* [0-9:]*\.[0-9][0-9][0-9] b=[0-9]*\.[0-9][0-9][0-9] ' "$T" || true)
[ "$BAD" = 0 ] || { echo "trace: $BAD malformed line(s)"; exit 1; }
echo "trace: OK ($(wc -l < "$T") lines)"
