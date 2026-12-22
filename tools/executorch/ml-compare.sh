#!/bin/sh
# On the Kobo: compare the C network and the ExecuTorch backend on the
# installed models (same results? how fast?). Installed by
# `make package ML=executorch` beside mathbook-bin. NickelMenu entry:
#   menu_item :main :ML compare :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/ml-compare.sh
# Results: data/ml-compare.txt. If ExecuTorch fails with the program mapped
# from storage, a second run reads it into memory (INKAPP_ET_LOAD=file).
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$DIR/data"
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
} > "$DIR/data/ml-compare.txt" 2>&1
