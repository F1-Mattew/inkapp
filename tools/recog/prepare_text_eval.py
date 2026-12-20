"""Build handwritten "words" from held-out CROHME letters, for eval_text.c.

usage: python3 prepare_text_eval.py OUT.bin DIR...
CROHME has no text, so each word is made of single letters cut from
validation expressions (the same 10% split as prepare_eval.py), scaled to
a common height and set on a baseline with a gap between letters and a
wider one between words. Record: int32 text length, text bytes, int32
n_strokes, then per stroke int32 n_points and float32 x,y pairs."""
import glob
import os
import random
import struct
import sys
import zlib

import inkml
from classes import ALIAS
from prepare import order_key

WORDS = ('the cat sat on a mat line slope mean data point error value test sum '
         'le chat est sur la table droite pente moyenne erreur valeur carre somme '
         'graph model train best fit hello world kobo maths notes').split()
TALL = set('bdfhklt') | set('ABCEFGHILMNPRSTVXY')
DESC = set('gpqy')


def bbox(strokes):
    xs = [x for s in strokes for x, _ in s]
    ys = [y for s in strokes for _, y in s]
    return min(xs), min(ys), max(xs), max(ys)


def main():
    out, dirs = sys.argv[1], sys.argv[2:]
    samples = {}
    for d in dirs:
        for path in sorted(glob.glob(os.path.join(d, '**', '*.inkml'), recursive=True)):
            if zlib.crc32(os.path.basename(path).encode()) % 10 != 0:
                continue
            r = inkml.read(path)
            if not r or not r[2]:
                continue
            _, strokes, symbols = r
            for lab, sids in symbols:
                lab = ALIAS.get(lab, lab)
                if len(lab) == 1 and lab.isalpha() and lab.islower():
                    st = [strokes[t] for t in sorted(sids, key=order_key) if strokes.get(t)]
                    if st:
                        samples.setdefault(lab, []).append(st)
    rnd = random.Random(1)
    n = 0
    with open(out, 'wb') as f:
        for k in range(300):
            words = [w for w in rnd.sample(WORDS, rnd.randint(1, 3)) if all(c in samples for c in w)]
            if not words:
                continue
            text = ' '.join(words)
            placed, x = [], 0.0
            for wi, w in enumerate(words):
                if wi:
                    x += 0.9
                for c in w:
                    st = rnd.choice(samples[c])
                    x0, y0, x1, y1 = bbox(st)
                    h = max(y1 - y0, 1e-6)
                    want = 1.0 if c in TALL else 0.6 if c not in DESC else 0.9
                    sc = want / h
                    base = 0.0 if c not in DESC else 0.35  # descenders go below the line
                    top = base - want
                    for s in st:
                        placed.append([((px - x0) * sc + x, (py - y0) * sc + top) for px, py in s])
                    x += (x1 - x0) * sc + 0.18
            b = text.encode()
            f.write(struct.pack('<i', len(b)) + b + struct.pack('<i', len(placed)))
            for s in placed:
                f.write(struct.pack('<i', len(s)))
                f.write(struct.pack('<%df' % (2 * len(s)), *[v for p in s for v in p]))
            n += 1
    print(n, 'texts')


if __name__ == '__main__':
    main()
