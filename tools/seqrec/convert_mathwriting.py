"""MathWriting InkML -> compact npz of features + LaTeX labels.

usage: python3 convert_mathwriting.py <mathwriting-2024 dir> <split> <out.npz> [max]
"""
import os, re, sys
import numpy as np
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(__file__))
import ink

TRACE = re.compile(r'<trace[^>]*>([^<]*)</trace>')
NORM = re.compile(r'<annotation type="normalizedLabel">([^<]*)</annotation>')
LAB = re.compile(r'<annotation type="label">([^<]*)</annotation>')


def unescape(s):
    return s.replace('&lt;', '<').replace('&gt;', '>').replace('&amp;', '&')


def read(path):
    txt = open(path, encoding='utf-8').read()
    m = NORM.search(txt) or LAB.search(txt)
    label = unescape(m.group(1).strip()) if m else ''
    strokes = []
    for t in TRACE.findall(txt):
        pts = [p.split()[:2] for p in t.strip().split(',') if p.strip()]
        strokes.append(np.array(pts, dtype=np.float64))
    return label, strokes


def one(path):
    label, strokes = read(path)
    return label, ink.features(strokes).astype(np.float16)


def main():
    root, split, out = sys.argv[1:4]
    mx = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    d = os.path.join(root, split)
    files = sorted(os.listdir(d))
    if mx:
        files = files[:mx]
    with Pool(4) as p:
        res = p.map(one, [os.path.join(d, f) for f in files], chunksize=256)
    labels = [r[0] for r in res]
    lens = np.array([len(r[1]) for r in res], np.int32)
    feats = np.concatenate([r[1] for r in res])
    np.savez(out, feats=feats, lens=lens, labels=np.array(labels, dtype=object))
    print(split, len(files), 'samples, points mean', lens.mean(), 'p95', np.percentile(lens, 95), 'max', lens.max())


if __name__ == '__main__':
    main()
