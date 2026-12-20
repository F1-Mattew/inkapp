"""Handwritten text lines in French and English, stitched from real
handwritten characters (glyphs.py) with synthetic accents.

usage: python3 synth_text.py GLYPHS.pkl LEXDIR OUT.npz COUNT SEED [train|eval] [OUT.bin]
LEXDIR holds fr.txt and en.txt (one word per line, most frequent first).
With OUT.bin the raw strokes are also written in the format of
tools/recog/eval_text.c, to score the old engine on the same lines."""
import os, pickle, random, struct, sys
import numpy as np
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ink

XH = set('acemnorsuvwxz')
ASC = set('bdfhkl')
DESC = set('gpqy')
ACC = {'é': ('e', 'acute'), 'è': ('e', 'grave'), 'ê': ('e', 'circ'), 'ë': ('e', 'trema'),
       'à': ('a', 'grave'), 'â': ('a', 'circ'), 'î': ('i', 'circ'), 'ï': ('i', 'trema'),
       'ô': ('o', 'circ'), 'ù': ('u', 'grave'), 'û': ('u', 'circ'), 'ü': ('u', 'trema'),
       'ç': ('c', 'cedil'), 'É': ('E', 'acute'), 'È': ('E', 'grave'), 'Ê': ('E', 'circ'),
       'À': ('A', 'grave'), 'Ç': ('C', 'cedil')}
SAME = {'c': 'C', 'o': 'O', 's': 'S', 'u': 'U', 'v': 'V', 'w': 'W', 'x': 'X', 'z': 'Z'}
PUNCT = '.,!?:;-\'()/'
ALPHABET = sorted(set('abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789')
                  | set(ACC) | set(PUNCT) | {' '})

G = None
LEX = None


def bank_for(bank):
    b = {k: list(v) for k, v in bank.items()}
    for lo, up in SAME.items():
        pool = b.get(lo, []) + b.get(up, [])
        b[lo] = b[up] = pool
    b['O'] = b['O'] + bank.get('0', [])
    b['l'] = b.get('l', []) + bank.get('1', [])[:200]
    return b


def bbox(st):
    p = np.concatenate(st)
    return p.min(0), p.max(0)


def jitter_affine(st, rnd, amt=1.0):
    a = np.radians(rnd.uniform(-5, 5) * amt)
    sh = rnd.uniform(-0.15, 0.15) * amt
    sx = np.exp(rnd.uniform(-0.12, 0.12) * amt)
    m = np.array([[np.cos(a), -np.sin(a)], [np.sin(a), np.cos(a)]]) @ np.array([[sx, sh], [0, 1]])
    return [s @ m.T for s in st]


def without_dot(st):
    if len(st) < 2:
        return st
    ext = [np.ptp(s, 0).max() for s in st]
    k = int(np.argmin(ext))
    return [s for i, s in enumerate(st) if i != k]


def accent(kind, cx, top, h, rnd):
    """Strokes of an accent centred on cx above y=top (y grows downward)."""
    w = h * rnd.uniform(0.25, 0.4)
    y0 = top - h * rnd.uniform(0.12, 0.3)
    n = lambda: rnd.gauss(0, h * 0.02)
    if kind == 'acute':
        return [np.array([[cx - w * 0.3 + n(), y0 + n()], [cx + w * 0.4 + n(), y0 - w * 0.9 + n()]])]
    if kind == 'grave':
        return [np.array([[cx - w * 0.4 + n(), y0 - w * 0.9 + n()], [cx + w * 0.3 + n(), y0 + n()]])]
    if kind == 'circ':
        return [np.array([[cx - w * 0.5 + n(), y0 + n()], [cx + n(), y0 - w * 0.7 + n()],
                          [cx + w * 0.5 + n(), y0 + n()]])]
    if kind == 'trema':
        d = h * 0.05
        return [np.array([[cx - w * 0.35, y0], [cx - w * 0.35 + d, y0 + d]]),
                np.array([[cx + w * 0.35, y0], [cx + w * 0.35 + d, y0 + d]])]
    # cedilla below the baseline
    t = np.linspace(0, 1, 6)
    xs = cx + w * 0.3 * np.sin(t * np.pi)
    ys = h * 0.05 + t * h * 0.35
    return [np.stack([xs, ys], 1) + np.array([n(), n()])]


def target(ch, rnd):
    """(top, bottom) of a character relative to the baseline, x-height = 1."""
    j = lambda v: v * rnd.uniform(0.9, 1.1)
    if ch in XH:
        return -j(1.0), 0.0
    if ch in ASC:
        return -j(1.75), 0.0
    if ch == 't':
        return -j(1.45), 0.0
    if ch == 'i':
        return -j(1.4), 0.0
    if ch == 'j':
        return -j(1.4), j(0.6)
    if ch in DESC:
        return -j(1.0), j(0.65)
    if ch == '.':
        return -0.15, 0.0
    if ch == ',':
        return -0.15, 0.35
    if ch == "'":
        return -1.75, -1.25
    if ch in ':;':
        return -1.0, 0.0 if ch == ':' else 0.35
    if ch == '-':
        return -0.55, -0.45
    if ch in '()':
        return -j(1.9), j(0.45)
    if ch == '/':
        return -j(1.8), j(0.2)
    return -j(1.65), 0.0  # capitals, digits, ! ?


def draw_char(ch, x, rnd, bank, h):
    base, acc = ACC.get(ch, (ch, None))
    pool = bank.get(base)
    if not pool:
        return None
    top, bot = target(base, rnd)
    wide = 2.6 if base in 'mwMW' else 1.7
    for _ in range(6):
        st = [np.array(s, np.float64) for s in rnd.choice(pool)]
        if acc and base in 'iï':
            st = without_dot(st)
        st = jitter_affine(st, rnd)
        lo, hi = bbox(st)
        gh = hi[1] - lo[1]
        gw = hi[0] - lo[0]
        if base in '.-,\'' or gw * (bot - top) / max(gh, 1e-3) <= wide * (bot - top):
            break
    if ch == '-':
        sc = rnd.uniform(0.4, 0.7) / max(gw, 1e-3)
    elif ch == '.':
        sc = 0.12 / max(gw, gh, 1e-3)
    else:
        sc = (bot - top) / max(gh, 1e-3)
        if gw * sc > 3.0:
            sc = 3.0 / gw
    st = [(s - [lo[0], lo[1]]) * sc + [x, top] for s in st]
    w = gw * sc
    if ch in '-':
        st = [s + [0, -0.5 - top] for s in st]
    extra = []
    if acc:
        t = top if base.islower() else top
        if base in 'iï':
            t = -1.0
        extra = accent(acc, x + w * rnd.uniform(0.4, 0.6), t if acc != 'cedil' else 0.0, 1.0, rnd)
    return st, extra, w


def make_text(rnd):
    k = rnd.random()
    lang = LEX['fr'] if rnd.random() < 0.6 else LEX['en']
    if k < 0.08:
        n = rnd.randint(1, 6)
        return ''.join(rnd.choice(ALPHABET[1:]) for _ in range(n))
    if k < 0.13:
        return str(rnd.randint(0, 10 ** rnd.randint(1, 5)))
    nw = rnd.choice([1, 1, 2, 2, 3, 3, 4, 5])
    words = []
    for _ in range(nw):
        i = min(int(rnd.expovariate(1 / 1500)), len(lang) - 1)
        words.append(lang[i])
    if rnd.random() < 0.25:
        words[0] = words[0][0].upper() + words[0][1:]
    if rnd.random() < 0.05:
        words = [w.upper() for w in words]
    t = ' '.join(words)
    if rnd.random() < 0.15:
        t += rnd.choice(['.', ',', '!', '?', ':', ' ?', ' !'])
    if rnd.random() < 0.05 and lang is LEX['fr']:
        t = rnd.choice(["l'", "d'", "j'", "c'", "n'", "qu'"]) + t
    return t


def make_line(text, rnd, bank):
    h = 1.0
    x = 0.0
    slant = rnd.uniform(-0.25, 0.3)
    gap = rnd.uniform(0.08, 0.35)
    wgap = rnd.uniform(0.6, 1.3)
    wobble = rnd.uniform(0, 0.08)
    strokes, pending = [], []
    for ch in text:
        if ch == ' ':
            strokes += pending; pending = []
            x += wgap + rnd.uniform(-0.1, 0.1)
            continue
        r = draw_char(ch, x, rnd, bank, h)
        if r is None:
            return None
        st, extra, w = r
        dy = rnd.gauss(0, wobble)
        st = [s + [0, dy] for s in st]
        extra = [s + [0, dy] for s in extra]
        strokes += st
        if extra:
            if rnd.random() < 0.7:
                strokes += extra
            else:
                pending += extra
        x += w + gap * rnd.uniform(0.6, 1.4)
    strokes += pending
    m = np.array([[1, -slant], [0, 1]])
    scale = rnd.uniform(20, 60)
    return [(s @ m.T) * scale for s in strokes]


def init(gpath, lexdir, which):
    global G, LEX
    G = bank_for(pickle.load(open(gpath, 'rb'))[which])
    LEX = {}
    for l in ('fr', 'en'):
        LEX[l] = [w.strip() for w in open(os.path.join(lexdir, l + '.txt'), encoding='utf-8') if w.strip()]


def job(seed):
    rnd = random.Random(seed)
    while True:
        t = make_text(rnd)
        st = make_line(t, rnd, G)
        if st is not None and t.strip():
            return t, st


def main():
    gpath, lexdir, out, count, seed = sys.argv[1:6]
    which = sys.argv[6] if len(sys.argv) > 6 else 'train'
    binout = sys.argv[7] if len(sys.argv) > 7 else None
    count, seed = int(count), int(seed)
    with Pool(4, initializer=init, initargs=(gpath, lexdir, which)) as p:
        res = p.map(job, range(seed * 10 ** 7, seed * 10 ** 7 + count), chunksize=500)
    feats = [ink.features(st).astype(np.float16) for _, st in res] if count < 20000 else None
    if feats is None:
        with Pool(4) as p:
            feats = p.map(_feat, [st for _, st in res], chunksize=500)
    lens = np.array([len(f) for f in feats], np.int32)
    np.savez(out, feats=np.concatenate(feats), lens=lens, labels=np.array([t for t, _ in res], dtype=object))
    if binout:
        with open(binout, 'wb') as f:
            for t, st in res:
                b = t.encode('utf-8')
                f.write(struct.pack('<i', len(b)) + b + struct.pack('<i', len(st)))
                for s in st:
                    f.write(struct.pack('<i', len(s)) + np.asarray(s, '<f4').tobytes())
    print(out, len(res), 'lines, points mean', lens.mean())


def _feat(st):
    return ink.features(st).astype(np.float16)


if __name__ == '__main__':
    main()
