#!/bin/sh
# Replays a recorded session in the simulator and checks every screen refresh.
# usage: tests/replay.sh BINARY SESSION_DIR [SHOTS_DIR]
# CONTENT=DIR replays with other courses than the app's own (the tests do).
# Exit code 0: identical; 3: differences (listed, first one saved as a PNG).
set -e
BIN="$1"
SESSION="$2"
SHOTS="${3:-build/replay}"
CONTENT="${CONTENT:-apps/math/content/courses}"
ROOT=$(mktemp -d)
DATA=$(mktemp -d)
trap 'rm -rf "$ROOT" "$DATA"' EXIT
mkdir -p "$SHOTS"
ln -s "$PWD/core/assets/fonts" "$ROOT/fonts"
ln -s "$PWD/$CONTENT" "$ROOT/content"
ln -s "$PWD/core/models" "$ROOT/models"
cp -R "$SESSION/start-data/." "$DATA/"
set +e
"$BIN" --root "$ROOT" --data "$DATA" --replay "$SESSION" --shots "$SHOTS" 2> "$DATA/log.txt"
RC=$?
set -e
grep "replay:" "$DATA/log.txt" | grep -v "refreshes checked" || true
exit $RC
