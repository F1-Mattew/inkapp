#!/bin/sh
# The Sync screen on a fake Kobo, through its start script, with a stand-in
# for the network helper (which has its own tests, in Go); and ink2svg.py.
# usage: tests/run_sync.sh [SHOTS_DIR]
set -e
mkdir -p "${1:-build/shots-sync}"
SHOTS=$(cd "${1:-build/shots-sync}" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
APP="$TMP/.adds/inkapp"
mkdir -p "$APP/sync" "$TMP/.adds/mathlab/data" "$TMP/.adds/.inkapp-update/old/inkapp"
ln -s "$(pwd)/core/assets/fonts" "$APP/fonts"
cp apps/sync/packaging/sync.sh "$APP/sync/"
cp build/host/sync "$APP/sync/sync-bin"
echo "lang fr" > "$TMP/.adds/mathlab/data/settings.txt"
export INKAPP_SYNC_RUN="$TMP/run" INKAPP_TRACE=off
# helper VERB --adds A --config C --status S: notes the call, writes a status
helper() {
	printf '#!/bin/sh\necho "$@" >> "%s"\n[ "$1" = undo ] && set -- "$@" x && printf "up idle\\ndown undone v0.1.0\\n" > "$7" && exit 0\nprintf "%s" > "$7"\n' "$TMP/calls" "$1" > "$APP/sync/inkapp-sync"
	chmod +x "$APP/sync/inkapp-sync"
}
run() { sh "$APP/sync/sync.sh" --sim "$1" --shots "$SHOTS" || { cat "$APP/sync/data/launch.log"; echo "sync: failed"; exit 1; }; }
said() { grep -q "$1" "$APP/sync/data/sync.log" || { cat "$APP/sync/data/sync.log"; echo "sync: expected '$1'"; exit 1; }; }

echo v0.1.0 > "$TMP/.adds/.inkapp-update/old/inkapp/version.txt"
helper 'up ok 12\ndown ok v0.2.0\n'
printf 'wait 1\nshot sync-1-done\ntap 632 1080\nwait 1\nshot sync-2-undone\ntap 1185 75\n' > "$TMP/s.txt"
run "$TMP/s.txt"
said "up: ok 12, down: ok v0.2.0"
said "up: idle, down: undone v0.1.0"
[ "$(cut -d' ' -f1-3 "$TMP/calls" | tr '\n' ';')" = "sync --adds $TMP/.adds;undo --adds $TMP/.adds;" ] || { cat "$TMP/calls"; echo "sync: wrong calls"; exit 1; }

# a helper that dies halfway, then one that finds no Wi-Fi; "Sync now" tries again
rm -r "$TMP/.adds/.inkapp-update"
helper 'up run 3/40\ndown wait\n'
printf 'wait 1\nshot sync-3-stopped\ntap 632 900\n' > "$TMP/s.txt"
run "$TMP/s.txt"
said "up: fail stopped, down: fail stopped"
[ "$(wc -l < "$TMP/calls")" -eq 4 ] || { cat "$TMP/calls"; echo "sync: the button did not start it again"; exit 1; }
rm "$TMP/.adds/mathlab/data/settings.txt"
helper 'up fail wifi\ndown fail wifi\n'
printf 'wait 1\nshot sync-4-no-wifi\n' > "$TMP/s.txt"
run "$TMP/s.txt"

# ink files become pictures: one page, one red ballpoint stroke from (100,200) to (300,250)
mkdir -p "$TMP/ink/ideas/slope"
printf 'MBINK4\n\001\000\001\000\000\000\000\001\005\002\000\000\000\144\000\310\000\200\054\001\372\000\200' > "$TMP/ink/ideas/slope/2.ink"
tools/ink2svg.py "$TMP/svg" "$TMP/ink" > /dev/null
grep -q 'points="100,200 300,250".*stroke="#C60C30" stroke-width="5"' "$TMP/svg/ideas/slope/2-p1.svg" || { echo "ink2svg: wrong picture"; exit 1; }
echo "sync OK: screenshots in $SHOTS"
