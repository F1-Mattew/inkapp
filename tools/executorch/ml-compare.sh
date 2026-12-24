#!/bin/sh
# On the Kobo: compare the C network and the ExecuTorch backend on the
# installed models (same results? how fast?). Installed by
# `make package ML=executorch` beside mathlab-bin. NickelMenu entry:
#   menu_item :main :ML compare :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathlab/ml-compare.sh
# Results: data/ml-compare.txt. If ExecuTorch fails with the program mapped
# from storage, a second run reads it into memory (INKAPP_ET_LOAD=file).
# The results go to a file in /tmp first, then to the storage with a sync:
# a run cut short by sleep or by plugging in USB once left ml-compare.txt
# full of stale disk blocks instead of text.
#
# It runs from a copy in /tmp: a run still going when a cable is plugged in
# must not keep the storage busy (Nickel could not share it cleanly).
DIR="$(cd "$(dirname "$0")" && pwd)"
RUN=/tmp/inkapp-ml-compare
if [ "$DIR" != "$RUN" ]; then
	rm -rf "$RUN"
	mkdir -p "$RUN/models" "$DIR/data" && cp "$DIR/ml-compare" "$DIR/ml-compare.sh" "$RUN/" || exit 1
	# only what it compares: /tmp is memory
	cp "$DIR"/models/math.* "$DIR"/models/text.* "$RUN/models/" || exit 1
	cd /
	INKAPP_ML_DEST="$DIR" exec /bin/sh "$RUN/ml-compare.sh"
fi
DEST="${INKAPP_ML_DEST:-$DIR}"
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
if grep -q " /mnt/onboard " /proc/mounts 2> /dev/null || [ "$DEST" = "${DEST#/mnt/onboard}" ]; then
	cp "$OUT" "$DEST/data/ml-compare.txt.tmp" && sync && mv "$DEST/data/ml-compare.txt.tmp" "$DEST/data/ml-compare.txt" && sync
	trace "done: $(tail -1 "$OUT")"
fi
rm -rf "$RUN"
