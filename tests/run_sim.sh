#!/bin/sh
# Runs the guided tour in the headless simulator and saves screenshots.
# usage: tests/run_sim.sh BINARY [SHOTS_DIR]
set -e
BIN="$1"
SHOTS="${2:-build/shots}"
ROOT=build/root-tests
export CONTENT=tests/fixtures/courses # the tours do not depend on the real courses
mkdir -p "$ROOT" "$SHOTS"
rm -f "$SHOTS"/*.png
ln -sfn ../../core/assets/fonts "$ROOT/fonts"
ln -sfn "../../$CONTENT" "$ROOT/content"
ln -sfn ../../core/models "$ROOT/models"
DATA=$(mktemp -d)
REC=$(mktemp -d)
"$BIN" --root "$ROOT" --data "$DATA" --sim tests/sim/tour.txt --shots "$SHOTS" --record "$REC/tour" 2> "$DATA/log.txt" || { cat "$DATA/log.txt"; exit 1; }
COUNT=$(ls "$SHOTS"/*.png | wc -l)
# the recorded tour replays with identical screen refreshes
./tests/replay.sh "$BIN" "$REC/tour" "$REC/shots" > "$REC/replay.txt" || { cat "$REC/replay.txt"; echo "recorded tour does not replay identically"; exit 1; }
# and the replay notices a refresh whose pixels differ (exit code 3)
cp -R "$REC/tour" "$REC/bad"
awk '/^P / && ++n == 40 { $8 = "00000000" } { print }' "$REC/tour/session.rec" > "$REC/bad/session.rec"
set +e; ./tests/replay.sh "$BIN" "$REC/bad" "$REC/shots" > "$REC/replay-bad.txt"; RC=$?; set -e
[ "$RC" = 3 ] && grep -q "pixels differ" "$REC/replay-bad.txt" || { cat "$REC/replay-bad.txt"; echo "replay missed a difference"; exit 1; }
REFRESHES=$(grep -c "^P " "$REC/tour/session.rec")
rm -r "$REC"
# progress must have been saved
grep -q "^item short-demo/signs/" "$DATA/progress.txt" || { echo "progress not saved"; exit 1; }
# the position in the unfinished lesson must have been kept
grep -qs "^pos [1-9]" "$DATA"/runs/short-demo/*.txt || { echo "lesson position not saved"; exit 1; }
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
# a missed exercise leads to the full course, which leads back to the same card
"$BIN" --root "$ROOT" --data "$DATA/redirect" --sim tests/sim/redirect.txt --shots "$SHOTS" 2> "$DATA/redirect.log" || { cat "$DATA/redirect.log"; exit 1; }
grep -q "full course full-demo/signed-numbers opened from card 3" "$DATA/redirect.log" && grep -q "lesson resumed at card 3" "$DATA/redirect.log" || { cat "$DATA/redirect.log"; echo "no way to the full course and back"; exit 1; }
# the last lesson of a course leads to the next course
"$BIN" --root "$ROOT" --data "$DATA/next" --sim tests/sim/next.txt --shots "$SHOTS" 2> "$DATA/next.log" || { cat "$DATA/next.log"; exit 1; }
grep -q "^lesson full-basics/counting 3" "$DATA/next/progress.txt" && grep -q "^resume full-demo/signed-numbers" "$DATA/next/progress.txt" || { cat "$DATA/next/progress.txt"; echo "the next course did not open"; exit 1; }
# the normal version has no check of the tablet: a tap where its button would be does nothing
printf 'tap 1000 60\nshot 46-no-check\n' > "$DATA/no-check.txt"
"$BIN" --root "$ROOT" --data "$DATA/no-check" --sim "$DATA/no-check.txt" --shots "$SHOTS" 2> "$DATA/no-check.log" || { cat "$DATA/no-check.log"; exit 1; }
[ "$(($(ls -d "$CONTENT"/*/ | wc -l) - 1))" = "$(sed -n 's/.*: \([0-9]*\) course(s)/\1/p' "$DATA/no-check.log")" ] || { cat "$DATA/no-check.log"; echo "the check is in the normal version"; exit 1; }
# the check of the tablet (debug version): answers are logged and can be changed; misses made on purpose count for nothing
INKAPP_DEBUG=1 "$BIN" --root "$ROOT" --data "$DATA/check" --today 20000 --sim tests/sim/check.txt --shots "$SHOTS" --record "$DATA/check-rec" 2> "$DATA/check.log" || { cat "$DATA/check.log"; exit 1; }
[ "$(cut -d' ' -f2,3 "$DATA/check/attempts.log" | tr '\n' ';')" = "ask=check-demo/seen/drag answer=B;ask=check-demo/seen/drag answer=A;lab=slope-curve level=1;lab=slope-curve level=1;lab=slope-curve level=1;" ] || { cat "$DATA/check/attempts.log"; echo "wrong check answers"; exit 1; }
grep -q "^lesson check-demo/seen" "$DATA/check/progress.txt" && ! grep -q "^item\|^resume" "$DATA/check/progress.txt" || { cat "$DATA/check/progress.txt"; echo "a check changed the progress"; exit 1; }
grep -q "^lab slope-curve 1 0 0 3" "$DATA/check/mastery.txt" || { cat "$DATA/check/mastery.txt"; echo "a check changed the level"; exit 1; }
# two handles that touch: the pen pulls the one on its side
INKAPP_DEBUG=1 "$BIN" --root "$ROOT" --data "$DATA/handles" --today 20000 --sim tests/sim/handles.txt --shots "$SHOTS" 2> "$DATA/handles.log" || { cat "$DATA/handles.log"; exit 1; }
grep -q "bell-area 1 [0-9]* 1 1 3.25 " "$DATA"/handles/runs/check-demo/edges.txt || { cat "$DATA"/handles/runs/check-demo/*.txt; echo "the wrong handle came"; exit 1; }
# interactive cards: every answer is logged, "another one" counts for the level only, and a drag replays
"$BIN" --root "$ROOT" --data "$DATA/labs" --today 20000 --sim tests/sim/labs.txt --shots "$SHOTS" --record "$DATA/labs-rec" 2> "$DATA/labs.log" || { cat "$DATA/labs.log"; exit 1; }
[ "$(cut -d' ' -f2,3,5,6 "$DATA/labs/attempts.log" | tr '\n' ';')" = "lab=match-curve level=1 try=1 right=0;lab=match-curve level=1 try=2 right=0;lab=match-curve level=1 try=3 right=1;lab=steepest level=1 try=1 right=1;" ] || { cat "$DATA/labs/attempts.log"; echo "wrong answers logged"; exit 1; }
grep -q "^lab steepest 1 1 0 1" "$DATA/labs/mastery.txt" || { cat "$DATA/labs/mastery.txt"; echo "mastery not saved"; exit 1; }
grep -q "^item full-demo/labs/tap " "$DATA/labs/progress.txt" || { cat "$DATA/labs/progress.txt"; echo "lab result not saved"; exit 1; }
# cells typed with the keypad: one wrong, corrected; the values are kept
"$BIN" --root "$ROOT" --data "$DATA/cells" --today 20000 --sim tests/sim/cells.txt --shots "$SHOTS" --record "$DATA/cells-rec" 2> "$DATA/cells.log" || { cat "$DATA/cells.log"; exit 1; }
[ "$(cut -d' ' -f2,3,5,6 "$DATA/cells/attempts.log" | tr '\n' ';')" = "lab=graph-backward level=1 try=1 right=0;lab=graph-backward level=1 try=2 right=1;" ] || { cat "$DATA/cells/attempts.log"; echo "wrong cells logged"; exit 1; }
grep -q "graph-backward 1 [0-9]* 0 -6 -6 -6 -18 " "$DATA"/cells/runs/full-demo/cells.txt || { cat "$DATA"/cells/runs/full-demo/*.txt; echo "cells not saved"; exit 1; }
./tests/replay.sh "$BIN" "$DATA/cells-rec" "$DATA/cells-shots" > "$DATA/replay.txt" || { cat "$DATA/replay.txt"; echo "typing in cells does not replay identically"; exit 1; }
./tests/replay.sh "$BIN" "$DATA/check-rec" "$DATA/check-shots" > "$DATA/replay.txt" || { cat "$DATA/replay.txt"; echo "a debug session does not replay identically"; exit 1; }
./tests/replay.sh "$BIN" "$DATA/labs-rec" "$DATA/labs-shots" > "$DATA/replay.txt" || { cat "$DATA/replay.txt"; echo "interactive session does not replay identically"; exit 1; }
echo "simulator tour OK: $COUNT screenshots in $SHOTS; recorded and replayed $REFRESHES refreshes"
rm -r "$DATA"
