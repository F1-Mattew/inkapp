#!/bin/sh
# The Kobo packages in build/kobo: static ARM binaries and, with "executorch",
# the models. With qemu-arm there too, the networks run: ExecuTorch against the
# C network, then the readers of text on a word drawn here.
#
#   tests/check_package.sh [executorch]      after "make package package-apps"
set -e
cd "$(dirname "$0")/.."
K=build/kobo
for b in mathlab-bin chess-bin launcher-bin sync-bin inkapp-sync inkapp-traced; do
	file "$K/$b" | grep -q "ARM, EABI5.*statically linked" || { echo "package: $b is not a static ARM binary"; exit 1; }
done
[ "$1" = executorch ] || exit 0

for m in math.pte text.pte line.pte line-fr.pte line-en.pte LICENSES-executorch.txt; do
	[ -s "$K/mathlab/models/$m" ] || { echo "package: no $m"; exit 1; }
done
grep -q "ExecuTorch backend" "$K/mathlab/mathlab-bin" || { echo "package: mathlab-bin has no ExecuTorch"; exit 1; }
QEMU=$(command -v qemu-arm || command -v qemu-arm-static) || { echo "package: no qemu-arm, networks not run"; exit 0; }
"$QEMU" "$K/ml-compare" "$K/mathlab/models"

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
python3 - "$TMP/hello.bin" << 'PY'
import struct, sys
# capitals on a 60 x 100 grid, 80 apart; strokes with a point every few units
letters = {"H": [[(0, 0), (0, 100)], [(60, 0), (60, 100)], [(0, 50), (60, 50)]],
           "E": [[(60, 0), (0, 0), (0, 100), (60, 100)], [(0, 50), (45, 50)]],
           "L": [[(0, 0), (0, 100), (55, 100)]],
           "O": [[(30, 0), (8, 15), (0, 50), (8, 85), (30, 100), (52, 85), (60, 50), (52, 15), (30, 0)]]}
word, strokes = "HELLO", []
for at, c in enumerate(word):
    for corners in letters[c]:
        pts = [corners[0]]
        for (a, b), (x, y) in zip(corners, corners[1:]):
            pts += [(a + (x - a) * k / 10, b + (y - b) * k / 10) for k in range(1, 11)]
        strokes.append([(100 + 80 * at + x, 200 + y) for x, y in pts])
with open(sys.argv[1], "wb") as f:
    f.write(struct.pack("i", len(word)) + word.encode() + struct.pack("i", len(strokes)))
    for s in strokes:
        f.write(struct.pack("i", len(s)) + b"".join(struct.pack("ff", *p) for p in s))
PY
for lang in fr en; do
	"$QEMU" "$K/read-lines" "$K/mathlab/models" $lang "$TMP/hello.bin" > "$TMP/out" 2> "$TMP/log" || { cat "$TMP/log"; exit 1; }
	cat "$TMP/log" "$TMP/out"
	cut -f2 "$TMP/out" | grep -qi "^hello$" || { echo "package: the $lang readers do not read HELLO"; exit 1; }
	[ "$(grep -c "reader" "$TMP/log")" -ge 2 ] || { echo "package: not both readers ran ($lang)"; exit 1; }
done
