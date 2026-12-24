"""Lines of French and English text, made of real handwritten characters (data.py) with drawn accents.
In half of the lines some letters are joined, as in quick notes: the pen goes on to the next letter without
leaving the paper. No free set of French handwriting with pen strokes exists; hence this script.

RECIPE holds what is worth trying to change; everything else is in the code."""
import random
from multiprocessing import Pool
import numpy as np
import data, ink

RECIPE = {
    'french': 0.6,         # share of the lines in French, the others are in English
    'joined': 0.5,         # share of the lines with joined letters
    'tied': (0.2, 1.0),    # in such a line, how often a letter goes on into the next one: from, to
    'hurried': 0.6,        # share of these lines written fast: corners are cut, small loops close up
    'hurry': (0.03, 0.35), # how much, in heights of an x: from, to
    # In joined lines, letter: ((drawn like, how often), ...). An e without its loop looks like a c or an i
    # without its dot, an n like a u, a u like a v. The word list tells which one is meant, if the model has
    # learnt to hesitate.
    'alike': {'e': (('c', 0.12), ('i', 0.08)), 'n': (('u', 0.06),), 'u': (('v', 0.08), ('n', 0.03)), 'a': (('u', 0.03),)},
}
XH = set('acemnorsuvwxz')
ASC = set('bdfhkl')
DESC = set('gpqy')
ACC = {'é': ('e', 'acute'), 'è': ('e', 'grave'), 'ê': ('e', 'circ'), 'ë': ('e', 'trema'),
       'à': ('a', 'grave'), 'â': ('a', 'circ'), 'î': ('i', 'circ'), 'ï': ('i', 'trema'),
       'ô': ('o', 'circ'), 'ù': ('u', 'grave'), 'û': ('u', 'circ'), 'ü': ('u', 'trema'),
       'ç': ('c', 'cedil'), 'É': ('E', 'acute'), 'È': ('E', 'grave'), 'Ê': ('E', 'circ'),
       'À': ('A', 'grave'), 'Ç': ('C', 'cedil')}
SAME = {'c': 'C', 'o': 'O', 's': 'S', 'u': 'U', 'v': 'V', 'w': 'W', 'x': 'X', 'z': 'Z'}
# The fixed tests (tests.npz), from easy to hard. They stay as they are when RECIPE changes.
TESTS = {
    'separate': {'joined': 0},
    'joined': {'joined': 1, 'tied': (0.7, 0.7), 'hurried': 0},
    'hurried': {'joined': 1, 'tied': (0.7, 0.7), 'hurried': 1, 'hurry': (0.03, 0.35), 'alike': RECIPE['alike']},
}
PUNCT = '.,!?:;-\'()/'
ALPHABET = sorted(set('abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789')
                  | set(ACC) | set(PUNCT) | {' '})

G = LEX = R = None  # the letters, the word lists and the recipe, in each process


def pools(bank):
    """Letters that look the same in both cases are shared."""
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


def draw_char(ch, x, rnd, bank, h, quick=False):
    base, acc = ACC.get(ch, (ch, None))
    dotless = False
    if quick:
        u = rnd.random()
        for like, often in R['alike'].get(base, ()):
            if u < often:
                base, dotless = like, like == 'i'
                break
            u -= often
    pool = bank.get(base)
    if not pool:
        return None
    top, bot = target('e' if dotless else base, rnd)
    wide = 2.6 if base in 'mwMW' else 1.7
    for _ in range(6):
        st = [np.array(s, np.float64) for s in rnd.choice(pool)]
        if (acc or dotless) and base in 'iï':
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
    lang = LEX['fr'] if rnd.random() < R['french'] else LEX['en']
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


def end_direction(s):
    """Unit direction of the pen at the end of s, over its last fifth of an x-height."""
    k = len(s) - 1
    while k > 0 and np.hypot(*(s[-1] - s[k])) < 0.2:
        k -= 1
    d = s[-1] - s[k]
    n = np.hypot(*d)
    return d / n if n > 1e-6 else np.zeros(2)


def join(a, b, rnd):
    """One stroke: a, a curve from its end to the start of b, then b."""
    p, q = a[-1], b[0]
    far = np.hypot(*(q - p))
    p1 = p + end_direction(a) * far * rnd.uniform(0.1, 0.5)
    q1 = q + end_direction(b[::-1]) * far * rnd.uniform(0.0, 0.35)
    t = np.linspace(0, 1, 10)[1:-1, None]
    curve = (1 - t) ** 3 * p + 3 * (1 - t) ** 2 * t * p1 + 3 * (1 - t) * t ** 2 * q1 + t ** 3 * q
    return np.concatenate([a, curve, b])


def hurry(s, amount):
    """The same stroke written fast: corners are cut and small loops close up,
    the more so along the middle of the stroke. amount: in x-heights."""
    if len(s) < 3 or amount <= 0:
        return s
    step = 0.04
    cum = np.concatenate([[0.0], np.cumsum(np.hypot(*np.diff(s, axis=0).T))])
    n = int(cum[-1] / step)
    if n < 6:
        return s
    t = np.linspace(0, cum[-1], n + 1)
    p = np.stack([np.interp(t, cum, s[:, 0]), np.interp(t, cum, s[:, 1])], 1)
    r = max(1, int(round(3 * amount / step)))
    k = np.exp(-0.5 * (np.arange(-r, r + 1) * step / amount) ** 2)
    k /= k.sum()
    # beyond the ends, the stroke goes on as its mirror image: the ends stay in place
    r = min(r, n)
    k = k[len(k) // 2 - r:len(k) // 2 + r + 1] / k[len(k) // 2 - r:len(k) // 2 + r + 1].sum()
    q = np.concatenate([2 * p[0] - p[r:0:-1], p, 2 * p[-1] - p[-2:-r - 2:-1]])
    return np.stack([np.convolve(q[:, c], k, 'valid') for c in (0, 1)], 1)


def split_mark(ch, st):
    """(body, mark): the dot of i and j, the bar of t, which are often written later."""
    if len(st) < 2 or ch not in 'ijt':
        return st, []
    size = [np.ptp(s, 0) for s in st]
    k = int(np.argmin([max(d) for d in size]) if ch != 't' else np.argmin([d[1] / (d[0] + 0.05) for d in size]))
    return [s for i, s in enumerate(st) if i != k], [st[k]]


def make_line(text, rnd, bank):
    """Strokes of the text, or None if a character has no sample."""
    joined = rnd.uniform(*R['tied']) if rnd.random() < R['joined'] else 0.0
    h = 1.0
    x = 0.0
    slant = rnd.uniform(-0.25, 0.3)
    gap = rnd.uniform(0.08, 0.35)
    wgap = rnd.uniform(0.6, 1.3)
    tall = 1.0
    if joined:
        gap = rnd.uniform(-0.05, 0.45)
        wgap = rnd.uniform(0.7, 2.2)
        slant = rnd.uniform(-0.1, 0.6)
        tall = rnd.uniform(0.9, 1.6)
    late = rnd.random() < 0.4  # dots and bars at the end of the word
    wobble = rnd.uniform(0, 0.08)
    strokes, pending = [], []
    tied = False  # the last stroke of strokes goes on into the next letter
    for ch in text:
        if ch == ' ':
            strokes += pending; pending = []
            x += wgap + rnd.uniform(-0.1, 0.1)
            tied = False
            continue
        r = draw_char(ch, x, rnd, bank, h, joined > 0)
        if r is None:
            return None
        st, extra, w = r
        dy = rnd.gauss(0, wobble)
        st = [s + [0, dy] for s in st]
        extra = [s + [0, dy] for s in extra]
        letter = ch.isalpha() and ch.islower()
        if joined and tall != 1.0 and ch in ASC:
            st = [s * [1, tall] for s in st]
        mark = []
        if joined and letter:
            st, mark = split_mark(ACC.get(ch, (ch, None))[0], st)
        if tied and letter and len(st[0]) > 1:
            strokes[-1] = join(strokes[-1], st[0], rnd)
            st = st[1:]
        strokes += st
        tied = joined and letter and len(strokes[-1]) > 1 and rnd.random() < joined
        if mark and (late or tied):
            pending += mark
        elif mark:
            strokes += mark
            tied = False
        if extra and tied:
            pending += extra
        elif extra:
            if rnd.random() < 0.7:
                strokes += extra
            else:
                pending += extra
        x += w + gap * rnd.uniform(0.6, 1.4)
    strokes += pending
    if joined and rnd.random() < R['hurried']:
        lo, hi = R['hurry']
        amount = lo + (hi - lo) * rnd.random() ** 1.5
        strokes = [hurry(s, amount) for s in strokes]
    m = np.array([[1, -slant], [0, 1]])
    scale = rnd.uniform(20, 60)
    return [(s @ m.T) * scale for s in strokes]


def init(part, lexicons, recipe):
    global G, LEX, R
    G, R = pools(data.load_letters()[part]), {**RECIPE, **recipe}
    LEX = {l: [w.split()[0] for w in open(p, encoding='utf-8')] for l, p in lexicons.items()}


def one(seed):
    rnd = random.Random(seed)
    while True:
        t = make_text(rnd)
        st = make_line(t, rnd, G)
        if st is not None and t.strip():
            return t, st


def one_features(seed):
    t, st = one(seed)
    return ink.features(st).astype(np.float16), t


def make(count, seed, lexicons, recipe={}, part='train', features=False):
    """count lines: [(text, strokes)], or [(features, text)] to train. lexicons: {'fr': file, 'en': file},
    one word per line, most frequent first. The same arguments always give the same lines."""
    with Pool(initializer=init, initargs=(part, lexicons, recipe)) as p:
        return p.map(one_features if features else one, range(seed * 10 ** 7, seed * 10 ** 7 + count), chunksize=200)
