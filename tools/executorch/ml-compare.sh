#!/bin/sh
# On the Kobo: compare the C network and the ExecuTorch backend on the
# installed models (same results? how fast?). Installed by
# `make package ML=executorch` beside mathbook-bin. NickelMenu entry:
#   menu_item :main :ML compare :cmd_spawn :quiet :exec /mnt/onboard/.adds/mathbook/ml-compare.sh
# Results: data/ml-compare.txt
DIR="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$DIR/data"
{
	date
	cat /proc/loadavg
	"$DIR/ml-compare" "$DIR/models"
	echo "exit code $?"
} > "$DIR/data/ml-compare.txt" 2>&1
