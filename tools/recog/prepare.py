"""Turn CROHME InkML files into the binary expression file read by features.c.

usage: python3 prepare.py OUT.bin train|val AUGMENT_COPIES DIR...

One file in ten (by a hash of its name) is kept for validation.

Each expression: int32 n_strokes, then per stroke: int32 class (-1 = not
trained, e.g. a whole word like \\sin), int32 symbol index, int32 n_points,
float32 x,y * n. Strokes are in writing order. Augmented copies get a small
random rotation, slant and stretch, as different hands would.
"""
import glob
import math
import os
import random
import struct
import sys
import zlib

import inkml
from classes import CLASSES, ALIAS

INDEX = {c: i for i, c in enumerate(CLASSES)}


def order_key(tid):
    try:
        return (0, int(tid))
    except ValueError:
        return (1, tid)


def affine(strokes, rnd):
    a = math.radians(rnd.uniform(-7, 7))
    sh = rnd.uniform(-0.25, 0.25)
    sy = rnd.uniform(0.85, 1.15)
    ca, sa = math.cos(a), math.sin(a)
    out = []
    for pts in strokes:
        q = []
        for x, y in pts:
            x2 = x + sh * y
            y2 = y * sy
            q.append((ca * x2 - sa * y2, sa * x2 + ca * y2))
        out.append(q)
    return out


def main():
    out, split, copies, dirs = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4:]
    files = []
    for d in dirs:
        files += sorted(glob.glob(os.path.join(d, '**', '*.inkml'), recursive=True))
    rnd = random.Random(7)
    n_expr = 0
    with open(out, 'wb') as f:
        for path in files:
            is_val = zlib.crc32(os.path.basename(path).encode()) % 10 == 0
            if is_val != (split == 'val'):
                continue
            r = inkml.read(path)
            if not r or not r[2]:
                continue
            _, strokes, symbols = r
            owner = {}
            for si, (lab, ids) in enumerate(symbols):
                lab = ALIAS.get(lab, lab)
                cls = INDEX.get(lab, -1)
                for t in ids:
                    owner[t] = (cls, si)
            ids = sorted(strokes.keys(), key=order_key)
            ids = [t for t in ids if t in owner and strokes[t]]
            if not ids:
                continue
            base = [strokes[t] for t in ids]
            for c in range(1 + copies):
                st = base if c == 0 else affine(base, rnd)
                f.write(struct.pack('<i', len(st)))
                for t, pts in zip(ids, st):
                    cls, si = owner[t]
                    f.write(struct.pack('<iii', cls, si, len(pts)))
                    f.write(struct.pack('<%df' % (2 * len(pts)), *[v for p in pts for v in p]))
                n_expr += 1
    print(n_expr, 'expressions')


if __name__ == '__main__':
    main()
