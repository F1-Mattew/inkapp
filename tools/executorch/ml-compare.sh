#!/bin/sh
# On the Kobo: compare the C network and the ExecuTorch backend on the
# installed models (same results? how fast?). Installed by
# `make package ML=executorch` beside mathbook-bin. NickelMenu entry:
#   menu_item :main :ML compare :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/ml-compare.sh
# Results: data/ml-compare.txt. If ExecuTorch fails with the program mapped
# from storage, a second run reads it into memory (INKAPP_ET_LOAD=file).
# The results go to a file in /tmp first, then to the storage with a sync:
# a run cut short by sleep or by plugging in USB once left ml-compare.txt
# full of stale disk blocks instead of text.
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$DIR/data"
OUT=/tmp/inkapp-ml-compare.txt
export INKAPP_TRACE="${INKAPP_TRACE:-/mnt/onboard/.adds/inkapp-trace/trace.log}"
trace() { [ "$INKAPP_TRACE" != off ] && echo "$(date '+%Y-%m-%d %H:%M:%S.000') b=$(cut -d' ' -f1 /proc/uptime) ml-compare.sh[$$] script $*" >> "$INKAPP_TRACE" 2> /dev/null; }
trace "start"
{
	date
	cat /proc/loadavg
	uname -a
	grep -m1 -i "features" /proc/cpuinfo
	"$DIR/ml-compare" "$DIR/models"
	RC=$?
	echo "exit code $RC"
	if [ "$RC" = 2 ]; then
		echo "--- second run, program read into memory"
		INKAPP_ET_LOAD=file "$DIR/ml-compare" "$DIR/models"
		echo "exit code $?"
	fi
} > "$OUT" 2>&1
cp "$OUT" "$DIR/data/ml-compare.txt.tmp" && sync && mv "$DIR/data/ml-compare.txt.tmp" "$DIR/data/ml-compare.txt" && sync
trace "done: $(tail -1 "$OUT")"
