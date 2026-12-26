#!/bin/sh
# Runs Chess and the launcher in the headless simulator.
# usage: tests/run_apps.sh [SHOTS_DIR]
set -e
SHOTS="${1:-build/shots-apps}"
ROOT=build/root-apps
mkdir -p "$ROOT" "$SHOTS"
rm -f "$SHOTS"/*.png
ln -sfn ../../core/assets/fonts "$ROOT/fonts"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# Chess: a full scripted run, recorded
build/host/chess --root "$ROOT" --data "$TMP/chess" --sim tests/sim/chess.txt --shots "$SHOTS" --record "$TMP/rec" 2> "$TMP/chess.log" || { cat "$TMP/chess.log"; exit 1; }
grep -q "^mode bot" "$TMP/chess/chess.txt" || { cat "$TMP/chess/chess.txt"; echo "chess: bot game not saved"; exit 1; }
grep -q "^human b" "$TMP/chess/chess.txt" || { echo "chess: colour not saved"; exit 1; }
# the bot opened, black answered e7e5, the bot replied: 3 moves, the second is e7e5
awk '/^moves/ { if (NF != 4 || $3 != "e7e5") exit 1 }' "$TMP/chess/chess.txt" || { cat "$TMP/chess/chess.txt"; echo "chess: unexpected moves against the bot"; exit 1; }
# the recording replays identically: the bot's moves come from the recording
cp -R "$TMP/rec/start-data" "$TMP/replay-data"
build/host/chess --root "$ROOT" --data "$TMP/replay-data" --replay "$TMP/rec" --shots "$TMP/replay-shots" 2> "$TMP/replay.log" || { cat "$TMP/replay.log"; echo "chess: recording does not replay identically"; exit 1; }
JOBS=$(grep -c "^E .* job " "$TMP/rec/session.rec")
[ "$JOBS" -ge 2 ] || { echo "chess: bot moves not recorded ($JOBS)"; exit 1; }
# a second run resumes the saved game
printf 'tap 632 490\nshot chess-09-resumed\n' > "$TMP/resume.txt"
build/host/chess --root "$ROOT" --data "$TMP/chess" --sim "$TMP/resume.txt" --shots "$SHOTS" 2>> "$TMP/chess.log" || { cat "$TMP/chess.log"; exit 1; }
grep -q "game resumed: 3 move(s)" "$TMP/chess.log" || { tail "$TMP/chess.log"; echo "chess: game not resumed"; exit 1; }

# launcher: a missing app is shown as not installed, or hidden if its line starts
# with "?"; a tap prints the command
mkdir -p "$TMP/apps/chess" && touch "$TMP/apps/chess/chess.sh"
ln -sfn "$(pwd)/core/assets/fonts" "$TMP/apps/fonts"
printf '# test list\nMath Lab|∑|Maths in ink|/nonexistent/mathlab.sh\n?Archive|∑|Hidden when missing|/nonexistent/mathbook.sh\nChess|♚|Two players or against a bot|chess/chess.sh --x\n?Kept|∑|Shown when present|chess/chess.sh --y\nbad line\n' > "$TMP/apps/apps.txt"
OUT=$(build/host/launcher --root "$TMP/apps" --data "$TMP/launcher" --sim tests/sim/launcher.txt --shots "$SHOTS" 2> "$TMP/launcher.log") || { cat "$TMP/launcher.log"; echo "launcher: no app started"; exit 1; }
[ "$OUT" = "chess/chess.sh --x" ] || { echo "launcher printed: $OUT"; exit 1; }
grep -q "3 app(s)" "$TMP/launcher.log" || { cat "$TMP/launcher.log"; echo "launcher: wrong app count"; exit 1; }
grep -q "line ignored" "$TMP/launcher.log" || { echo "launcher: bad line not reported"; exit 1; }
# the close button prints nothing and exits 1
set +e; OUT=$(printf 'tap 1185 75\n' > "$TMP/close.txt"; build/host/launcher --root "$TMP/apps" --data "$TMP/launcher" --sim "$TMP/close.txt" 2>/dev/null); RC=$?; set -e
[ "$RC" = 1 ] && [ -z "$OUT" ] || { echo "launcher: close gave $RC '$OUT'"; exit 1; }
# Sync has its own place under the list; the language button is Math Lab's setting
mkdir -p "$TMP/apps/sync/data" "$TMP/mathlab/data" && touch "$TMP/apps/sync/sync.sh"
echo v0.1.0 > "$TMP/apps/version.txt"; echo "= v0.2.0 2026-12-26 1" > "$TMP/apps/sync/data/releases.txt"; echo "other 1" > "$TMP/mathlab/data/settings.txt"
printf 'Math Lab|∑|Ideas to play with, and full courses|/nonexistent/mathlab.sh\nChess|♚|Two players, or against a bot with six levels|chess/chess.sh\nSync|⇅|Old line|sync/sync.sh\n' > "$TMP/apps/apps.txt"
printf 'shot launcher-02-sync\ntap 980 75\nshot launcher-03-french\ntap 632 1570\n' > "$TMP/sync.txt"
OUT=$(build/host/launcher --root "$TMP/apps" --data "$TMP/launcher" --sim "$TMP/sync.txt" --shots "$SHOTS" 2> /dev/null)
[ "$OUT" = "sync/sync.sh" ] || { echo "launcher: Sync gave '$OUT'"; exit 1; }
[ "$(cat "$TMP/mathlab/data/settings.txt")" = "$(printf 'lang fr\nother 1')" ] || { echo "launcher: language not saved"; exit 1; }
# the debug version adds its own tools, and says what it is
cp apps/launcher/packaging/debug-apps.txt "$TMP/apps/"
printf '?Tool|●|A tool|chess/chess.sh --tool\n' >> "$TMP/apps/debug-apps.txt"
printf 'shot launcher-04-debug\ntap 632 770\n' > "$TMP/debug.txt"
OUT=$(INKAPP_DEBUG=1 build/host/launcher --root "$TMP/apps" --data "$TMP/launcher" --sim "$TMP/debug.txt" --shots "$SHOTS" 2> /dev/null)
[ "$OUT" = "chess/chess.sh --tool" ] || { echo "launcher: debug tool gave '$OUT'"; exit 1; }
# the switch turns it on, then off, and asks for a restart
printf 'tap 632 1430\n' > "$TMP/switch.txt"
switch() { INKAPP_DEBUG=$1 build/host/launcher --root "$TMP/apps" --data "$TMP/launcher" --sim "$TMP/switch.txt" 2> /dev/null; }
[ "$(switch "")" = restart ] && [ -f "$TMP/launcher/debug" ] || { echo "launcher: debug mode not switched on"; exit 1; }
[ "$(switch 1)" = restart ] && [ ! -e "$TMP/launcher/debug" ] || { echo "launcher: debug mode not switched off"; exit 1; }

# inkapp.sh and debug.sh: the trace and the debug version only when asked for, for the apps started too
K="$TMP/kobo/.adds" && mkdir -p "$K/inkapp"
cp apps/launcher/packaging/*.sh "$K/inkapp/"
printf '#!/bin/sh\n[ -e "$0.done" ] && exit 1\ntouch "$0.done"\necho "echo debug=\\$INKAPP_DEBUG trace=\\$INKAPP_TRACE"\n' > "$K/inkapp/launcher-bin"
printf '#!/bin/sh\ntouch "$0.ran"\n' > "$K/inkapp/inkapp-traced"
chmod +x "$K/inkapp/launcher-bin" "$K/inkapp/inkapp-traced"
env -u INKAPP_TRACE sh "$K/inkapp/inkapp.sh"
grep -q "^debug= trace=$" "$K/inkapp/data/launch.log" && [ ! -e "$K/inkapp-trace" ] && [ ! -e "$K/inkapp/inkapp-traced.ran" ] || { cat "$K/inkapp/data/launch.log"; echo "inkapp.sh: the normal version debugs"; exit 1; }
rm "$K/inkapp/launcher-bin.done"
env -u INKAPP_TRACE sh "$K/inkapp/inkapp.sh" --debug
grep -q "^debug=1 trace=$K/inkapp-trace/trace.log$" "$K/inkapp/data/launch.log" && grep -q "inkapp.sh\[[0-9]*\] script back to Nickel" "$K/inkapp-trace/trace.log" || { cat "$K/inkapp/data/launch.log"; echo "inkapp.sh: no debug version"; exit 1; }
# the switch, used twice in one go: on, an app, off (the watcher is stopped), an app
rm -r "$K/inkapp-trace" "$K/inkapp/data" "$K/inkapp/launcher-bin.done"
mkdir -p "$TMP/bin" && printf '#!/bin/sh\necho "$@" >> "%s/killed"\n' "$TMP" > "$TMP/bin/killall" && chmod +x "$TMP/bin/killall"
cat > "$K/inkapp/launcher-bin" << 'H'
#!/bin/sh
echo x >> "$0.n"
case $(wc -l < "$0.n") in
1) touch "$(dirname "$0")/data/debug"; echo restart ;;
3) rm "$(dirname "$0")/data/debug"; echo restart ;;
2 | 4) echo 'echo "debug=$INKAPP_DEBUG trace=$INKAPP_TRACE"' ;;
*) exit 1 ;;
esac
H
env -u INKAPP_TRACE PATH="$TMP/bin:$PATH" sh "$K/inkapp/inkapp.sh"
[ "$(grep "^debug=" "$K/inkapp/data/launch.log")" = "$(printf 'debug=1 trace=%s\ndebug= trace=' "$K/inkapp-trace/trace.log")" ] && [ "$(cat "$TMP/killed")" = inkapp-traced ] || { cat "$K/inkapp/data/launch.log"; echo "inkapp.sh: the switch does not work"; exit 1; }
COUNT=$(ls "$SHOTS"/*.png | wc -l)
echo "apps OK: chess ($JOBS bot moves recorded and replayed), launcher; $COUNT screenshots in $SHOTS"
