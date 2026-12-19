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
DATA=$(mktemp -d)
"$BIN" --root "$ROOT" --data "$DATA" --sim tests/sim/tour.txt --shots "$SHOTS" 2> "$DATA/log.txt" || { cat "$DATA/log.txt"; exit 1; }
COUNT=$(ls "$SHOTS"/*.png | wc -l)
# progress must have been saved
grep -q "^item road-to-regression/signs/" "$DATA/progress.txt" || { echo "progress not saved"; exit 1; }
echo "simulator tour OK: $COUNT screenshots in $SHOTS"
rm -r "$DATA"
