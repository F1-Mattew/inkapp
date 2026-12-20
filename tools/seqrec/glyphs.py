"""Collect single handwritten characters (letters, digits, punctuation) from
CROHME and MathWriting's symbols/ folder, for synth_text.py.

usage: python3 glyphs.py OUT.pkl CROHME_DIR MATHWRITING_DIR
CROHME files in the evaluation split (crc32(name) % 10 == 0, as in
tools/recog/prepare_eval.py) are kept apart under the key 'eval'."""
import glob, os, pickle, re, sys, zlib
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'recog'))
import inkml
from prepare import order_key

KEEP = set('abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,!?:;-()\'/+=')
ALIAS = {'\\prime': "'", '\\lt': '<', '\\gt': '>'}


def add(bank, lab, strokes):
    strokes = [np.asarray(s, np.float32) for s in strokes if len(s)]
    if strokes:
        bank.setdefault(lab, []).append(strokes)


def main():
    out, crohme, mw = sys.argv[1:4]
    train, ev = {}, {}
    for path in sorted(glob.glob(os.path.join(crohme, '**', '*.inkml'), recursive=True)):
        r = inkml.read(path)
        if not r or not r[2]:
            continue
        _, strokes, symbols = r
        bank = ev if zlib.crc32(os.path.basename(path).encode()) % 10 == 0 else train
        for lab, sids in symbols:
            lab = ALIAS.get(lab, lab)
            if lab in KEEP:
                add(bank, lab, [strokes[t] for t in sorted(sids, key=order_key) if strokes.get(t)])
    tr = re.compile(r'<trace[^>]*>([^<]*)</trace>')
    lb = re.compile(r'<annotation type="label">([^<]*)</annotation>')
    for f in sorted(os.listdir(os.path.join(mw, 'symbols'))):
        txt = open(os.path.join(mw, 'symbols', f)).read()
        lab = ALIAS.get(lb.search(txt).group(1).strip(), lb.search(txt).group(1).strip())
        if lab in KEEP:
            add(train, lab, [[p.split()[:2] for p in t.strip().split(',') if p.strip()] for t in tr.findall(txt)])
    pickle.dump({'train': train, 'eval': ev}, open(out, 'wb'))
    for k in sorted(KEEP):
        print(k, len(train.get(k, [])), len(ev.get(k, [])))


if __name__ == '__main__':
    main()
