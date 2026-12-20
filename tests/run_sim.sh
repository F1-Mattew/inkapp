#!/bin/sh
# Runs the guided tour in the headless simulator and saves screenshots.
# usage: tests/run_sim.sh BINARY [SHOTS_DIR]
set -e
BIN="$1"
SHOTS="${2:-build/shots}"
ROOT=build/root
mkdir -p "$ROOT" "$SHOTS"
ln -sfn ../../assets/fonts "$ROOT/fonts"
ln -sfn ../../content/courses "$ROOT/content"
ln -sfn ../../models "$ROOT/models"
DATA=$(mktemp -d)
"$BIN" --root "$ROOT" --data "$DATA" --sim tests/sim/tour.txt --shots "$SHOTS" 2> "$DATA/log.txt" || { cat "$DATA/log.txt"; exit 1; }
COUNT=$(ls "$SHOTS"/*.png | wc -l)
# progress must have been saved
grep -q "^item road-to-regression/signs/" "$DATA/progress.txt" || { echo "progress not saved"; exit 1; }
# the position in the unfinished lesson must have been kept
grep -qs "^pos [1-9]" "$DATA"/runs/road-to-regression/*.txt || { echo "lesson position not saved"; exit 1; }
# a second run opens the course and continues that lesson where it was left
printf 'tap 600 1000\ntap 60 60\ntap 280 520\nshot 24-resumed\n' > "$DATA/resume.txt"
"$BIN" --root "$ROOT" --data "$DATA" --sim "$DATA/resume.txt" --shots "$SHOTS" 2>> "$DATA/log.txt" || { cat "$DATA/log.txt"; exit 1; }
grep -q "lesson resumed at card" "$DATA/log.txt" || { tail -15 "$DATA/log.txt"; cat "$DATA"/runs/*/*.txt; echo "lesson not resumed"; exit 1; }
grep -q 'recognition: formula model loaded, text model loaded' "$DATA/log.txt" || { grep recognition "$DATA/log.txt"; echo "line models not loaded"; exit 1; }
grep -q 'convert: 20 strokes -> "x=' "$DATA/log.txt" || { grep convert "$DATA/log.txt"; echo "formula not converted"; exit 1; }
grep -q 'convert to text: line 1, 13 strokes -> "droite fit"' "$DATA/log.txt" || { grep "convert" "$DATA/log.txt"; echo "text not converted"; exit 1; }
# switch the whole app to French on the home screen; the choice is kept
printf 'tap 237 60\nshot 26-home-fr\ntap 600 1000\nshot 27-course-fr\n' > "$DATA/lang.txt"
"$BIN" --root "$ROOT" --data "$DATA" --sim "$DATA/lang.txt" --shots "$SHOTS" 2>> "$DATA/log.txt" || { cat "$DATA/log.txt"; exit 1; }
grep -q "^lang fr" "$DATA/settings.txt" || { echo "language not saved"; exit 1; }
grep -q "card shown in fr" "$DATA/log.txt" || { echo "card not translated"; exit 1; }
echo "simulator tour OK: $COUNT screenshots in $SHOTS"
rm -r "$DATA"
