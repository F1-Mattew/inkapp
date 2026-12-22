#!/bin/sh
# kobo-bench2.sh - READ-ONLY benchmark of the fixed ExecuTorch export (length buckets + weight cache).
# Needs bench/bench2-wc and bench/seq_buckets.pte next to this script. Writes bench2-<time>.txt only.
DIR="$(cd "$(dirname "$0")" && pwd)"; OUT="$DIR/bench2-$(date +%Y%m%d-%H%M%S).txt"
exec > "$OUT" 2>&1
mkdir -p /tmp/bench2 && cp -f "$DIR/bench/bench2-wc" "$DIR/bench/seq_buckets.pte" /tmp/bench2/ && chmod 755 /tmp/bench2/bench2-wc
cd /tmp/bench2 || exit 1
echo "cpu online before: $(cat /sys/devices/system/cpu/online)"
for pass in 1 2; do
  echo "=== pass $pass"
  ./bench2-wc seq_buckets.pte 50 120 250 500
  echo "cpu online: $(cat /sys/devices/system/cpu/online)"
done
cd / && rm -rf /tmp/bench2
echo "=== done $(date)"; sync
