"""Write validation expressions with their LaTeX for eval.c.

usage: python3 prepare_eval.py OUT.bin DIR...
Each record: int32 latex length, latex bytes, int32 n_strokes, then per
stroke int32 true class (-1 unknown) and int32 symbol index, int32 n_points
and float32 x,y pairs (writing order). The true symbols let eval.c test the
layout step alone ("oracle" mode)."""
import glob
import os
import struct
import sys
import zlib

import inkml
from classes import CLASSES, ALIAS
from prepare import order_key

INDEX = {c: i for i, c in enumerate(CLASSES)}


def main():
    out, dirs = sys.argv[1], sys.argv[2:]
    n = 0
    with open(out, 'wb') as f:
        for d in dirs:
            for path in sorted(glob.glob(os.path.join(d, '**', '*.inkml'), recursive=True)):
                if zlib.crc32(os.path.basename(path).encode()) % 10 != 0:
                    continue
                r = inkml.read(path)
                if not r or not r[2] or not r[0]:
                    continue
                latex, strokes, symbols = r
                owner = {}
                for si, (lab, sids) in enumerate(symbols):
                    for t in sids:
                        owner[t] = (INDEX.get(ALIAS.get(lab, lab), -1), si)
                ids = [t for t in sorted(strokes, key=order_key) if strokes[t]]
                b = latex.encode()
                f.write(struct.pack('<i', len(b)) + b + struct.pack('<i', len(ids)))
                for t in ids:
                    pts = strokes[t]
                    cls, si = owner.get(t, (-1, -1))
                    f.write(struct.pack('<iii', cls, si, len(pts)))
                    f.write(struct.pack('<%df' % (2 * len(pts)), *[v for p in pts for v in p]))
                n += 1
    print(n, 'expressions')


if __name__ == '__main__':
    main()
