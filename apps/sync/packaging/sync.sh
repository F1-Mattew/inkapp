#!/bin/sh
# Start Sync on a Kobo (docs/sync.md). From the Kobo menu, which turns Wi-Fi on:
#   menu_item :main :Sync :nickel_wifi :autoconnect
#     chain_success :cmd_spawn :quiet :exec /mnt/onboard/.adds/inkapp/sync/sync.sh
# or from the inkapp list, when Wi-Fi is already on.
DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$DIR")" # fonts are shared: ROOT/fonts
ADDS="$(dirname "$ROOT")"
APP=sync
[ -f "$DIR/trial.sh" ] && . "$DIR/trial.sh"
RUN="${INKAPP_SYNC_RUN:-/tmp/inkapp-sync}"
mkdir -p "$DIR/data" "$RUN"
# An update replaces these programs, and a download goes on after the screen
# has closed: run copies, off the shared storage. A copy still running keeps
# its file when another one takes its name.
for F in sync-bin inkapp-sync; do
	cp "$DIR/$F" "$RUN/$F.new" && mv -f "$RUN/$F.new" "$RUN/$F" || exit 1
done
SPEAK=en
grep -q '^lang fr' "$ADDS/mathlab/data/settings.txt" 2> /dev/null && SPEAK=fr
export INKAPP_TRACE="${INKAPP_TRACE:-/mnt/onboard/.adds/inkapp-trace/trace.log}"
cd / || exit 1
"$RUN/sync-bin" --root "$ROOT" --run "$RUN" --adds "$ADDS" --lang "$SPEAK" "$@" >> "$DIR/data/launch.log" 2>&1
RC=$?
# 10: a version was installed or put back, show it. Or a new version that did
# not get to its first screen: again, and trial.sh ends up putting the old one back.
if [ "$RC" = 10 ] || { [ -n "$INKAPP_TRIAL" ] && [ -f "$INKAPP_TRIAL" ]; }; then
	exec /bin/sh "$DIR/sync.sh" "$@"
fi
exit "$RC"
