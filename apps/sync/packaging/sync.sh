#!/bin/sh
# Start Sync on a Kobo (docs/sync.md). From the Kobo menu, which turns Wi-Fi on:
#   menu_item :main :Sync :nickel_wifi :autoconnect
#     chain_success :cmd_spawn :quiet :exec /mnt/onboard/.adds/inkapp/sync/sync.sh
# or from the inkapp list, when Wi-Fi is already on.
DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(dirname "$DIR")" # fonts are shared: ROOT/fonts
ADDS="$(dirname "$ROOT")"
RUN="${INKAPP_SYNC_RUN:-/tmp/inkapp-sync}"
mkdir -p "$DIR/data" "$RUN"
# An update replaces these programs: run copies, off the shared storage.
cp "$DIR/sync-bin" "$DIR/inkapp-sync" "$RUN/" || exit 1
SPEAK=en
grep -q '^lang fr' "$ADDS/mathlab/data/settings.txt" 2> /dev/null && SPEAK=fr
export INKAPP_TRACE="${INKAPP_TRACE:-/mnt/onboard/.adds/inkapp-trace/trace.log}"
cd / || exit 1
exec "$RUN/sync-bin" --root "$ROOT" --run "$RUN" --adds "$ADDS" --lang "$SPEAK" "$@" >> "$DIR/data/launch.log" 2>&1
