#!/bin/sh
# The start script of Math Lab on a fake Kobo: its first start takes over the
# progress of the old Math Workbook, without touching it; later starts do not.
set -e
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
OLD="$TMP/mathbook/data" NEW="$TMP/mathlab"
mkdir -p "$OLD/ink/school-courses/mean" "$OLD/ink/road-to-regression/signs" "$NEW"
printf 'mathbook-progress 1\nstreak 4 20000\nresume road-to-regression/signs\nlesson school-courses/mean 3 9 10\nlesson road-to-regression/signs 2 5 8\nitem school-courses/mean/2 3 20010 4 1\n' > "$OLD/progress.txt"
printf 'lang fr\n' > "$OLD/settings.txt"
printf 'ink' > "$OLD/ink/school-courses/mean/2.ink"
cp apps/math/packaging/mathlab.sh "$NEW/"
printf '#!/bin/sh\necho started "$@"\n' > "$NEW/mathlab-bin" && chmod +x "$NEW/mathlab-bin"
BEFORE=$(find "$TMP/mathbook" -type f -exec cksum {} + | sort)
INKAPP_TRACE=off sh "$NEW/mathlab.sh"
grep -q "^started --root $NEW" "$NEW/data/launch.log" || { cat "$NEW/data/launch.log"; echo "package: the app was not started"; exit 1; }
printf 'mathbook-progress 1\nstreak 4 20000\nlesson school-courses/mean 3 9 10\nitem school-courses/mean/2 3 20010 4 1\n' | cmp - "$NEW/data/progress.txt" || { echo "package: progress not imported"; exit 1; }
grep -q "lang fr" "$NEW/data/settings.txt" && [ -e "$NEW/data/ink/school-courses/mean/2.ink" ] || { echo "package: settings or ink not imported"; exit 1; }
[ "$BEFORE" = "$(find "$TMP/mathbook" -type f -exec cksum {} + | sort)" ] || { echo "package: the archive was changed"; exit 1; }
# progress made since then is kept
printf 'mathlab-progress 1\nstreak 9 20009\n' > "$NEW/data/progress.txt"
INKAPP_TRACE=off sh "$NEW/mathlab.sh"
grep -q "streak 9" "$NEW/data/progress.txt" || { echo "package: progress overwritten"; exit 1; }
# and without an old app there is nothing to import
mv "$TMP/mathbook" "$TMP/gone" && rm -r "$NEW/data"
INKAPP_TRACE=off sh "$NEW/mathlab.sh"
[ ! -e "$NEW/data/progress.txt" ] || { echo "package: imported from nowhere"; exit 1; }
echo "package OK: Math Workbook progress imported once, archive untouched"
