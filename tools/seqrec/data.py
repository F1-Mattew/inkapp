"""The handwriting the line models learn from: reading, cleaning, packing.

letters.npz   single characters written by people, cleaned; tests.npz: lines made of the letters
              of 51 people who are in no training. Both are in the repository, made by build().
Sources, both CC BY-NC-SA 4.0: CROHME (kaggle.com/datasets/rtatman/handwritten-mathematical-expressions)
and MathWriting (storage.googleapis.com/mathwriting_data/mathwriting-2024.tgz)."""
import collections, glob, hashlib, os, re, struct, sys, zlib
from multiprocessing import Pool
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'recog')]
import ink, inkml
from prepare import order_key

CHARS = set("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,!?:;-()'/+=")
ALIAS = {'\\prime': "'", '\\lt': '<', '\\gt': '>'}
note = lambda text, kind: (re.findall(rf'<annotation type="{kind}">([^<]*)<', text) or [''])[0].strip()


def for_test(writer):
    """One writer in seven is only for the tests. 141 is the draw that gives them the most samples
    of the rarest letters."""
    return writer not in ('', 'Unknown') and zlib.crc32(f'141{writer}'.encode()) % 7 == 0


def files(root):
    return sorted(glob.glob(os.path.join(root, '**', '*.inkml'), recursive=True))


def read_crohme(path):
    """(LaTeX, strokes in writing order, [(character, its strokes)], writer), or None: damaged, or no labels."""
    r = inkml.read(path)
    if not r:
        return None
    tex, strokes, symbols = r
    pick = lambda ids: [np.asarray(strokes[k], np.float64) for k in sorted(ids, key=order_key) if strokes.get(k)]
    return (tex, pick(strokes), [(ALIAS.get(c, c), pick(ids)) for c, ids in symbols],
            note(open(path, encoding='utf-8', errors='replace').read(), 'writer'))


def read_mathwriting(path):
    """(LaTeX, strokes)"""
    text = open(path, encoding='utf-8').read()
    tex = note(text, 'normalizedLabel') or note(text, 'label')
    return (tex.replace('&lt;', '<').replace('&gt;', '>').replace('&amp;', '&'),
            [np.array([p.split()[:2] for p in t.strip().split(',') if p.strip()], np.float64)
             for t in re.findall(r'<trace[^>]*>([^<]*)</trace>', text)])


def same_ink(strokes):
    """The same for two copies of one drawing, whatever their size and place."""
    p = np.concatenate(strokes)
    size = max(np.ptp(p, 0).max(), 1e-6)
    return hashlib.md5(b'|'.join(np.round((s - p.min(0)) / size * 200).astype(np.int16).tobytes() for s in strokes)).digest()


def letters(crohme, mathwriting):
    """Every labelled character, cleaned: {'train' or 'eval': {character: [strokes]}} and the counts."""
    raw, unread = [], 0
    with Pool() as p:
        for r in p.imap(read_crohme, files(crohme), chunksize=100):
            unread += r is None
            raw += [(c, st, r[3]) for c, st in r[2]] if r else []
        for tex, st in p.imap(read_mathwriting, files(os.path.join(mathwriting, 'symbols')), chunksize=100):
            raw.append((ALIAS.get(tex, tex), st, ''))
    raw = [(c, [s for s in st if len(s)], w) for c, st, w in raw if c in CHARS]
    seen = {}
    for c, st, w in raw:  # the yearly editions of CROHME repeat each other; keep the copy that names its writer
        k = same_ink(st) if st else None
        if st and (k not in seen or (w and not seen[k][2])):
            seen[k] = (c, st, w)
    bank = {'train': collections.defaultdict(list), 'eval': collections.defaultdict(list)}
    for c, st, w in seen.values():
        bank['eval' if for_test(w) else 'train'][c].append(st)
    count = {'files without labels, or damaged': unread, 'characters': len(raw), 'copies removed': len(raw) - len(seen),
             'kept to train': sum(map(len, bank['train'].values())), 'kept to test': sum(map(len, bank['eval'].values()))}
    return bank, count


# ---- packing: a stroke keeps only the points where it turns, as small whole numbers --------------

def turns(s, off=1.0):
    """The points of s from which the polyline through them is never further than off (Douglas-Peucker)."""
    keep, todo = {0, len(s) - 1}, [(0, len(s) - 1)]
    while todo:
        a, b = todo.pop()
        if b - a < 2:
            continue
        d, q = s[b] - s[a], s[a + 1:b] - s[a]
        t = np.clip(q @ d / max(d @ d, 1e-9), 0, 1)
        far = np.hypot(*(q - t[:, None] * d).T)
        k = int(far.argmax())
        if far[k] > off:
            keep.add(a + 1 + k)
            todo += [(a, a + 1 + k), (a + 1 + k, b)]
    return s[sorted(keep)]


def whole(st):  # one step of a letter
    return np.ptp(np.concatenate(st), 0).max() / 250


def stroke(st):  # one step of a line
    return np.median([np.ptp(s, 0).max() for s in st]) / 60


def pack(inks, step):
    """Arrays for np.savez; only the shapes stay, not the sizes."""
    xy, points, strokes = [], [], []
    for st in inks:
        low, unit = np.concatenate(st).min(0), max(step(st), 1e-6)
        st = [turns((s - low) / unit) for s in st]
        xy += st
        points += [len(s) for s in st]
        strokes.append(len(st))
    move = np.diff(np.round(np.concatenate(xy)).astype(np.int16), axis=0, prepend=np.int16(0))
    return {'xy': move.T.copy(), 'points': np.array(points, np.uint16), 'strokes': np.array(strokes, np.uint16)}


def unpack(d):
    st = np.split(np.cumsum(d['xy'], 1, np.int32).T.astype(np.float32), np.cumsum(d['points'])[:-1])
    ends = np.cumsum(d['strokes'].astype(int))
    return [st[a:b] for a, b in zip(ends - d['strokes'], ends)]


def build(crohme, mathwriting, tests):
    """Make letters.npz and tests.npz. tests(bank): {name: [(text, strokes)]}."""
    bank, count = letters(crohme, mathwriting)
    out = {}
    for part, b in bank.items():
        for k, v in pack([st for c in sorted(b) for st in b[c]], whole).items():
            out[f'{part}_{k}'] = v
        out[part + '_label'] = np.array([c for c in sorted(b) for _ in b[c]])
    np.savez_compressed(os.path.join(HERE, 'letters.npz'), **out)
    out = {}
    for name, made in tests(load_letters()['eval']).items():
        for k, v in pack([st for _, st in made], stroke).items():
            out[f'{name}_{k}'] = v
        out[name + '_label'] = np.array([t for t, _ in made])
    np.savez_compressed(os.path.join(HERE, 'tests.npz'), **out)
    return count


def load_letters():
    d, bank = np.load(os.path.join(HERE, 'letters.npz')), {}
    for part in ('train', 'eval'):
        bank[part] = collections.defaultdict(list)
        for c, st in zip(d[part + '_label'], unpack({k: d[f'{part}_{k}'] for k in ('xy', 'points', 'strokes')})):
            bank[part][str(c)].append(st)
    return bank


def load_tests():
    """{name: [(text, strokes)]}"""
    d = np.load(os.path.join(HERE, 'tests.npz'))
    return {n: list(zip(map(str, d[n + '_label']), unpack({k: d[f'{n}_{k}'] for k in ('xy', 'points', 'strokes')})))
            for n in (k[:-6] for k in d.files if k.endswith('_label'))}


# ---- formulas ------------------------------------------------------------------------------------

DROP = {'\\left', '\\right', '\\limits', '\\mbox', '\\displaystyle', '\\!', '\\,', '\\;', '\\big', '\\Big', '\\bigg', '\\Bigg'}
SUB = {'\\lt': '<', '\\gt': '>', '\\leq': '\\le', '\\geq': '\\ge', '\\neq': '\\ne', '\\to': '\\rightarrow', "'": '\\prime', '$': '',
       '\\ldots': '...', '\\dots': '...', '\\cdots': '...', **{'\\' + f: f for f in ('sin', 'cos', 'tan', 'log', 'lim', 'ln', 'exp')}}


def tokenize(tex):
    return re.findall(r'\\[a-zA-Z]+|\\.|[^\s]', tex)


def as_mathwriting(tex):
    """A CROHME label written the way MathWriting writes it: plain function names, braces after ^ and _."""
    t = [y for x in tokenize(tex.strip().strip('$')) if x not in DROP
         for y in (tokenize(SUB[x]) if x in SUB else [x])]
    out, i = '', 0
    while i < len(t):
        braces = t[i] in ('^', '_') and i + 1 < len(t) and t[i + 1] != '{'
        for x in [t[i], '{', t[i + 1], '}'] if braces else [t[i]]:
            out += x + (' ' if x[0] == '\\' and x[1:].isalpha() else '')
        i += 2 if braces else 1
    return out.replace(' {', '{').strip()


def _crohme(path):
    r = read_crohme(path)
    # one file in ten measures both engines (tools/recog/prepare_eval.py)
    if not r or not r[0] or not r[1] or for_test(r[3]) or zlib.crc32(os.path.basename(path).encode()) % 10 == 0:
        return None
    return ink.features(r[1]).astype(np.float16), as_mathwriting(r[0])


def _mathwriting(path):
    tex, st = read_mathwriting(path)
    return ink.features(st).astype(np.float16), tex


def formulas(folder, crohme=False):
    """[(features, LaTeX)] of a folder of CROHME or MathWriting."""
    with Pool() as p:
        return [r for r in p.imap(_crohme if crohme else _mathwriting, files(folder), chunksize=200) if r]


# ---- your own pages ------------------------------------------------------------------------------

def read_page(path):
    """The pen strokes of an .ink file of the app, all pages one after the other (layout: core/src/ink/ink.c)."""
    d, pos, out = open(path, 'rb').read(), 9, []
    assert d[:7] == b'MBINK4\n', path
    for page in range(struct.unpack_from('<H', d, 7)[0]):
        n, = struct.unpack_from('<I', d, pos); pos += 4
        for _ in range(n):
            pen = d[pos]; pos += 3
            if pen == 8:  # a converted formula
                pos += 2 + struct.unpack_from('<H', d, pos)[0]
            k, = struct.unpack_from('<I', d, pos); pos += 4
            if pen < 4:
                p = np.frombuffer(d, np.dtype([('xy', '<i2', 2), ('p', 'u1')]), k, pos)['xy'].astype(np.float32)
                out.append(p + [0, 10000 * page])
            pos += 5 * k
    return out


def cut(strokes, n):
    """The strokes in n lines, written one after the other: the cuts that keep each line the flattest."""
    y = np.array([(s[:, 1].min() + s[:, 1].max()) / 2 for s in strokes])
    m, k = len(y), np.arange(len(y) + 1)
    one, two = np.append(0, np.cumsum(y)), np.append(0, np.cumsum(y * y))
    # uneven[a, b]: sum of the squared distances of strokes a..b-1 to their mean height
    count = np.maximum(k[None] - k[:, None], 1)
    uneven = np.where(k[None] > k[:, None], two[None] - two[:, None] - (one[None] - one[:, None]) ** 2 / count, np.inf)
    best, back = uneven[0], []
    for _ in range(n - 1):
        total = best[:, None] + uneven
        back.append(total.argmin(0))
        best = total.min(0)
    ends = [m]
    for b in reversed(back):
        ends.append(int(b[ends[-1]]))
    ends = [0, *reversed(ends)]
    return [strokes[a:b] for a, b in zip(ends, ends[1:])]


def mine(folder):
    """[(text, strokes)] from pages NAME.ink with their text in NAME.txt: one line of text per line of
    writing, no formulas, written one after the other."""
    out = []
    for path in sorted(glob.glob(os.path.join(folder, '*.ink'))):
        text = [l.strip() for l in open(path[:-4] + '.txt', encoding='utf-8') if l.strip()]
        out += zip(text, cut(read_page(path), len(text)))
    return out
