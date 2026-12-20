"""CROHME InkML -> npz like convert_mathwriting.py, labels rewritten in
MathWriting's normalised LaTeX. The evaluation split of tools/recog
(crc32(name) % 10 == 0) is left out.

usage: python3 convert_crohme.py OUT.npz DIR..."""
import glob, os, sys, zlib
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'recog'))
import ink, inkml, tokens
from prepare import order_key

DROP = {'\\left', '\\right', '\\limits', '\\mbox', '\\displaystyle', '\\!', '\\,', '\\;', '\\big', '\\Big', '\\bigg', '\\Bigg'}
SUB = {'\\lt': '<', '\\gt': '>', '\\leq': '\\le', '\\geq': '\\ge', '\\neq': '\\ne', '\\ldots': '\\cdots',
       '\\dots': '\\cdots', '\\to': '\\rightarrow', "'": '\\prime', '$': ''}
# MathWriting writes function names as plain letters and "..." as dots
EXPAND = {'\\sin': 'sin', '\\cos': 'cos', '\\tan': 'tan', '\\log': 'log', '\\lim': 'lim',
          '\\ln': 'ln', '\\exp': 'exp', '\\cdots': '...'}


def normalise(tex):
    t = [SUB.get(x, x) for x in tokens.tokenize(tex.strip().strip('$')) if x not in DROP]
    t = [y for x in t for y in (list(EXPAND[x]) if x in EXPAND else [x]) if y]
    out, i = [], 0
    while i < len(t):
        out.append(t[i])
        if t[i] in ('^', '_') and i + 1 < len(t) and t[i + 1] != '{':
            out += ['{', t[i + 1], '}']
            i += 2
            continue
        i += 1
    return ''.join(x + (' ' if x.startswith('\\') and x[1:].isalpha() else '') for x in out).replace(' {', '{').strip()


def main():
    out, dirs = sys.argv[1], sys.argv[2:]
    feats, labels = [], []
    for d in dirs:
        for path in sorted(glob.glob(os.path.join(d, '**', '*.inkml'), recursive=True)):
            if zlib.crc32(os.path.basename(path).encode()) % 10 == 0:
                continue
            r = inkml.read(path)
            if not r:
                continue
            tex, strokes, _ = r
            st = [np.array(strokes[k], np.float64) for k in sorted(strokes, key=order_key) if strokes[k]]
            if not st or not tex:
                continue
            feats.append(ink.features(st).astype(np.float16))
            labels.append(normalise(tex))
    lens = np.array([len(f) for f in feats], np.int32)
    np.savez(out, feats=np.concatenate(feats), lens=lens, labels=np.array(labels, dtype=object))
    print(len(labels), 'expressions', labels[:5])


if __name__ == '__main__':
    main()
