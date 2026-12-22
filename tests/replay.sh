#!/bin/sh
# Replays a recorded session in the simulator and checks every screen refresh.
# usage: tests/replay.sh BINARY SESSION_DIR [SHOTS_DIR]
# Exit code 0: identical; 3: differences (listed, first one saved as a PNG).
set -e
BIN="$1"
SESSION="$2"
SHOTS="${3:-build/replay}"
ROOT=build/root
mkdir -p "$ROOT" "$SHOTS"
ln -sfn ../../core/assets/fonts "$ROOT/fonts"
ln -sfn ../../apps/math/content/courses "$ROOT/content"
ln -sfn ../../core/models "$ROOT/models"
DATA=$(mktemp -d)
trap 'rm -rf "$DATA"' EXIT
cp -R "$SESSION/start-data/." "$DATA/"
set +e
"$BIN" --root "$ROOT" --data "$DATA" --replay "$SESSION" --shots "$SHOTS" 2> "$DATA/log.txt"
RC=$?
set -e
grep "replay:" "$DATA/log.txt" | grep -v "refreshes checked" || true
exit $RC
