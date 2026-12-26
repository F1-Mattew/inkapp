#!/bin/sh
# The Sync screen on a fake Kobo, through its start script, with a stand-in
# for the network helper (which has its own tests, in Go); the first starts
# after an update, with the real helper; and ink2svg.py.
# usage: tests/run_sync.sh [SHOTS_DIR]
set -e
mkdir -p "${1:-build/shots-sync}"
SHOTS=$(cd "${1:-build/shots-sync}" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
ADDS="$TMP/.adds" APP="$TMP/.adds/inkapp" UPD="$TMP/.adds/.inkapp-update"
mkdir -p "$APP/sync/data" "$ADDS/mathlab/data"
ln -s "$(pwd)/core/assets/fonts" "$APP/fonts"
cp apps/sync/packaging/sync.sh apps/sync/packaging/trial.sh "$APP/sync/"
cp build/host/sync "$APP/sync/sync-bin"
echo v0.1.0 > "$APP/version.txt"
echo "lang fr" > "$ADDS/mathlab/data/settings.txt"
export INKAPP_SYNC_RUN="$TMP/run" FAKE="$TMP" TZ=UTC
# The stand-in: notes the call, then does what the real one would leave behind.
cat > "$APP/sync/inkapp-sync" << 'H'
#!/bin/sh
VERB=$1 RUN="$FAKE/run" UPD="$FAKE/.adds/.inkapp-update" APP="$FAKE/.adds/inkapp"
echo "$VERB $(echo "$*" | sed -n 's/.*--version //p')" >> "$FAKE/calls"
echo $$ > "$RUN/$VERB.pid"
case $VERB in
check)
	[ -f "$FAKE/offline" ] && echo "fail wifi" > "$RUN/check" && exit 1
	cp "$FAKE/releases.txt" "$APP/sync/data/releases.txt" ;;
send)
	[ -f "$FAKE/models" ] && echo "models 45" > "$RUN/send" && exec sleep 4
	echo "ok 12 new" > "$RUN/send"; exit ;;
get)
	mkdir -p "$UPD/part" && echo "v0.3.0 1000 x" > "$UPD/part/package"
	if [ ! -f "$FAKE/fast" ]; then
		head -c 455 /dev/zero > "$UPD/part/zip"
		echo "run v0.3.0 45" > "$RUN/get"
		exec sleep 20
	fi
	rm -r "$UPD/part"; echo v0.3.0 > "$UPD/downloaded" ;;
erase) rm -rf "$UPD/part" "$UPD/downloaded" ;;
install)
	mkdir -p "$UPD/old/inkapp"; mv "$APP/version.txt" "$UPD/old/inkapp/"; mv "$UPD/downloaded" "$APP/version.txt" ;;
undo) mv "$UPD/old/inkapp/version.txt" "$APP/version.txt" ;;
esac
echo "ok x" > "$RUN/$VERB"
H
chmod +x "$APP/sync/inkapp-sync"
printf '= v0.3.0 2026-12-28 81100352\nen Faster pen\nfr Stylo plus rapide, sans aucun retard même quand on écrit très vite sur une page déjà pleine\n* PR 70\n= v0.1.0 2026-12-25 81100352\n* First\n' > "$TMP/releases.txt"
run() { printf "$1" > "$TMP/s.txt"; sh "$APP/sync/sync.sh" --wait-helper --sim "$TMP/s.txt" --shots "$SHOTS" || { cat "$APP/sync/data/launch.log" "$APP/sync/data/sync.log"; echo "sync: failed"; exit 1; }; }
bad() { cat "$TMP/calls" "$APP/sync/data/sync.log"; echo "sync: $1"; exit 1; }
calls() { [ "$(tr -s '\n ' ';;' < "$TMP/calls")" = "$1" ] || bad "expected the calls $1"; : > "$TMP/calls"; }

# opening it only looks for versions; the notes leave on a tap
run 'shot sync-1-main\ntap 1000 300\nwait 1\nshot sync-2-sent\n'
calls "check;send;"
touch "$TMP/models"
run 'tap 1000 300\nshot sync-2-models\n'
rm "$TMP/models"
calls "check;send;"
# choose a version, download it, leave: it goes on; come back and pause it
run 'tap 600 850\nshot sync-3-version\ntap 632 1380\nwait 1000\nshot sync-4-downloading\n'
calls "check;get;v0.3.0;"
flock -n "$TMP/run/get.lock" true && bad "the download stopped with the screen"
run 'shot sync-5-back\ntap 600 850\ntap 632 1380\nshot sync-6-paused\n'
flock -n "$TMP/run/get.lock" true || bad "the download was not paused"
[ -f "$UPD/part/zip" ] || bad "pausing lost the download"
calls "check;"
# finish it: nothing is installed until asked; the screen starts again on the new version
touch "$TMP/fast"
run 'tap 600 850\ntap 632 1380\nwait 1000\nshot sync-7-ready\n'
[ "$(cat "$APP/version.txt")" = v0.1.0 ] || bad "installed without being asked"
run 'tap 600 850\ntap 632 1380\nwait 1000\n'
grep -q "closed (10)" "$APP/sync/data/sync.log" || bad "did not start again after installing"
[ "$(cat "$APP/version.txt")" = v0.3.0 ] || bad "not installed"
rm "$ADDS/mathlab/data/settings.txt"
run 'shot sync-8-installed\n'
: > "$TMP/calls"
# no Wi-Fi: the versions already seen stay; and going back
touch "$TMP/offline"
run 'shot sync-9-no-wifi\n'
run 'tap 632 1580\nwait 1000\n'
[ "$(cat "$APP/version.txt")" = v0.1.0 ] || bad "did not go back"

# The first starts after an update (trial.sh), with the real helper
(cd apps/sync/helper && ${GO:-go} build -o "$TMP/helper" .)
fresh() { # version 2 is in place, version 1 in old/
	rm -rf "$UPD" "$ADDS/x" && mkdir -p "$UPD/old/inkapp" "$UPD/old/x" "$ADDS/x"
	cp "$TMP/helper" "$APP/sync/inkapp-sync"
	echo v0.1.0 > "$UPD/old/inkapp/version.txt"; echo v0.2.0 > "$APP/version.txt"
	START='ADDS="$(dirname "$(dirname "$0")")" APP=x; . "$ADDS/inkapp/sync/trial.sh"'
	printf '%s\necho "old $INKAPP_TRIAL"\n' "$START" > "$UPD/old/x/x.sh"
	printf '%s\necho "new $INKAPP_TRIAL"\n%s\n' "$START" "$1" > "$ADDS/x/x.sh"
	: > "$UPD/trial-x"
}
is() { OUT=$(sh "$ADDS/x/x.sh"); [ "$OUT" = "$1" ] || { echo "trial: '$OUT', expected '$1'"; exit 1; }; }
fresh 'rm -f "$INKAPP_TRIAL"' # an app that works
is "new $UPD/trial-x"; is "new "; is "new "
fresh ':' # one that never shows its screen: the third start is the old version
is "new $UPD/trial-x"; is "new $UPD/trial-x"; is "old "; is "old "
[ "$(cat "$APP/version.txt") $(cat "$UPD/reverted")" = "v0.1.0 v0.2.0" ] || { echo "trial: wrong versions"; exit 1; }
# an installation cut short is finished before the app starts
fresh ':'
rm -r "$UPD/old" "$UPD/trial-x"
mkdir -p "$UPD/new/inkapp" "$UPD/new/x"
echo v0.3.0 | tee "$UPD/ready" > "$UPD/new/inkapp/version.txt"
printf 'echo finished\n' > "$UPD/new/x/x.sh"
is "finished"
[ "$(cat "$APP/version.txt")" = v0.3.0 ] && [ ! -e "$UPD/ready" ] || { echo "trial: not finished"; exit 1; }
# a new Sync that crashes puts the old one back in one go
fresh ':'
echo v0.2.0 > "$APP/version.txt"; mkdir -p "$UPD/old/inkapp/sync"; : > "$UPD/trial-sync"
cp "$APP/sync/sync-bin" "$UPD/old/inkapp/sync/"
printf '#!/bin/sh\nexit 1\n' > "$APP/sync/sync-bin"
printf 'shot sync-10-reverted\n' > "$TMP/s.txt"
echo "lang fr" > "$ADDS/mathlab/data/settings.txt"
timeout 60 sh "$APP/sync/sync.sh" --sim "$TMP/s.txt" --shots "$SHOTS" || { cat "$APP/sync/data/launch.log"; echo "trial: Sync did not come back"; exit 1; }
[ "$(cat "$APP/version.txt")" = v0.1.0 ] || { echo "trial: a broken Sync stayed"; exit 1; }

# ink files become pictures: one page, one red ballpoint stroke from (100,200) to (300,250)
mkdir -p "$TMP/ink/ideas/slope"
printf 'MBINK4\n\001\000\001\000\000\000\000\001\005\002\000\000\000\144\000\310\000\200\054\001\372\000\200' > "$TMP/ink/ideas/slope/2.ink"
tools/ink2svg.py "$TMP/svg" "$TMP/ink" > /dev/null
grep -q 'points="100,200 300,250".*stroke="#C60C30" stroke-width="5"' "$TMP/svg/ideas/slope/2-p1.svg" || { echo "ink2svg: wrong picture"; exit 1; }
echo "sync OK: screenshots in $SHOTS"
