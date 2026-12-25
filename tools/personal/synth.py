"""New formulas and sentences made of one person's own symbols (pages.py), laid out as on their pages.

A few dozen lines are too few to train with. Their symbols, put together again in thousands of other ways,
are enough to teach a model a hand. What the person never wrote comes from other people (seqrec/letters.npz)."""
import collections
import pathlib
import random
import re
import sys

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "seqrec")]
import data
import lines

LOW = set("acemnorsuvwxz")     # letters as high as an x
BELOW = set("gjpqyfçÇ")        # letters that go below the line in quick writing
TOKEN = re.compile(r"\\[a-zA-Z]+|[^\s]")


def low(strokes):
    p = np.concatenate(strokes)
    return p[:, 0].min(), p[:, 1].max(), max(np.ptp(p[:, 1]), 1e-3)


def jitter(strokes, r, much=1.0):
    a, sh = np.radians(r.uniform(-4, 4) * much), r.uniform(-0.1, 0.1) * much
    sx, sy = np.exp(r.uniform(-0.12, 0.12) * much), np.exp(r.uniform(-0.1, 0.1) * much)
    m = np.array([[np.cos(a), -np.sin(a)], [np.sin(a), np.cos(a)]]) @ np.array([[sx, sh], [0, sy]])
    return [s @ m.T for s in strokes]


# ---- formulas: heights are counted in digits, 0 is the foot of the digits ------------------------

def own_symbols(annotated):
    bank = collections.defaultdict(list)
    for l in annotated:
        if l["kind"] != "math":
            continue
        drawn = [(s, st) for s, st in l["units"] if st]
        digits = [low(st) for s, st in drawn if s in "0123456789"]
        ref = digits or [low(st) for _, st in drawn]
        height, foot = np.median([h for _, _, h in ref]), np.median([b for _, b, _ in ref])
        small = False
        for s, st in l["units"]:
            small = s in "{^_" or (small and s != "}")
            if not st:
                continue
            x, b, h = low(st)
            if "\\frac" in l["text"] or small or (s.isalpha() and not digits):  # its place says nothing: keep the shape
                if s.isalnum():
                    tall = 1.0 if s.isdigit() or s in lines.ASC or s == "i" else 0.65
                    bank[s].append([(p - [x, b]) / h * tall for p in st])
                continue
            bank[s].append([(p - [x, foot]) / height for p in st])
    return bank


def other_symbols(r, each=300):
    size = {"+": (0.6, -0.2), "=": (0.3, -0.3), ",": (0.3, 0.15), "(": (1.4, 0.2), ")": (1.4, 0.2)}
    bank, out = data.load_letters()["train"], {}
    for c in "0123456789abcinxyz()+-=,":
        out[c] = []
        for st in r.sample(bank[c], min(each, len(bank[c]))):
            x, b, h = low(st)
            tall, down = size.get(c, (0.65 if c in LOW else 1.0, 0))
            by = tall / h
            if c in "-=":  # these have a width, not a height
                by, down = 0.6 / max(np.ptp(np.concatenate(st)[:, 0]), 1e-3), -0.45 if c == "-" else -0.3
            out[c].append([(p - [x, b]) * by + [0, down] for p in st])
    return out


def formula(r):
    """The kind of sums written under the exercises."""
    number = lambda: str(r.choice([r.randint(0, 9), r.randint(0, 99), r.randint(0, 99), r.randint(100, 999)]))
    letter = lambda: r.choice("xxabnic")
    term = lambda: r.choice([number, number, number, letter, lambda: number() + letter(), lambda: letter() + "^{2}"])()
    sign = lambda: r.choice(["", "-"])
    kind = r.random()
    if kind < 0.12:
        return number()
    if kind < 0.20:
        return "-" + number()
    if kind < 0.30:
        return "=" + sign() + term()
    if kind < 0.36:
        return ",".join(number() for _ in range(r.randint(2, 4)))
    if kind < 0.44:
        return letter() + "=" + sign() + number()
    if kind < 0.50:
        return number() + "\\rightarrow " + r.choice(["", "+"]) + number() + "\\rightarrow " + r.choice(["", "-", "+"]) + number()
    if kind < 0.62:
        return r.choice(["", "=", "x=", number() + "+"]) + "\\frac{" + sign() + term() + "}{" + term() + "}"
    out = r.choice(["", "", "-"]) + term()
    for _ in range(r.randint(1, 4)):
        t, k = term(), r.random()
        if k < 0.35:
            t = "(" + r.choice(["-", "-", "+", ""]) + t + r.choice(["", "", "-" + number(), "+" + term()]) + ")"
        elif k < 0.40:
            t = "[" + number() + "-(" + sign() + number() + ")]"
        elif k < 0.43:
            t = "-" + t
        out += r.choice(["+", "-", "\\times ", "+", "-", "="]) + t
    return out + (r.choice(["=", "=" + number()]) if r.random() < 0.1 else "")


def set_row(tokens, own, others, r, gap, mine):
    """(strokes, width), or None if nobody wrote one of the symbols."""
    x, out, i = 0.0, [], 0

    def group(i):
        depth, j = 0, i
        while True:
            depth += (tokens[j] == "{") - (tokens[j] == "}")
            j += 1
            if not depth:
                return tokens[i + 1:j - 1], j
    while i < len(tokens):
        t, raised, scale = tokens[i], 0.0, 1.0
        if t == "\\frac":
            a, i = group(i + 1)
            b, i = group(i)
            a, b = (set_row(k, own, others, r, gap, mine) for k in (a, b))
            if not a or not b:
                return None
            wide = max(a[1], b[1]) + r.uniform(0.2, 0.8)
            tilt = r.uniform(-0.12, 0.02) * wide
            up, down = -0.75 - r.uniform(0.1, 0.5), 1.0 + r.uniform(-0.1, 0.4)
            over = [p + [x + (wide - a[1]) / 2, up] for p in a[0]]
            under = [p + [x + (wide - b[1]) / 2, down] for p in b[0]]
            bar = [np.array([[x, -0.45 - tilt / 2], [x + wide / 2, -0.45], [x + wide, -0.45 + tilt / 2]])]
            out += over + bar + under if r.random() < 0.8 else over + under + bar
            x += wide + gap
            continue
        if t in "^_":
            raised, scale, t = (-0.75 if t == "^" else 0.3), r.uniform(0.35, 0.6), tokens[i + 2]
            i += 3
        pool = (own.get(t) if r.random() < mine else None) or others.get(t) or own.get(t)
        if not pool:
            return None
        st = [p * scale + [0, raised] for p in jitter(r.choice(pool), r)]
        left, _, _ = low(st)
        wide, shift = np.ptp(np.concatenate(st)[:, 0]), r.gauss(0, 0.05)
        out += [p + [x - left, shift] for p in st]
        x += wide + gap * r.uniform(0.4, 1.6) * (1.3 if t in ("+", "-", "=", "\\times", "\\rightarrow") else 1)
        i += 1
    return out, x


def make_formula(own, others, r, mine=0.8):
    """(LaTeX, strokes)"""
    while True:
        tex = formula(r)
        made = set_row(TOKEN.findall(tex), own, others, r, r.choice([0.15, 0.3, 0.5, 0.8]), mine)
        if made:
            tilt = np.array([[1, r.uniform(-0.06, 0.03)], [0, 1]])
            return tex.strip(), [(p @ tilt * 100).astype(np.float32) for p in made[0]]


# ---- text: heights are counted in x, 0 is the line -----------------------------------------------

def own_letters(annotated):
    bank = collections.defaultdict(list)
    for l in annotated:
        drawn = [(s, st) for s, st in l["units"] if st]
        letters = [(s, np.concatenate(st)) for s, st in drawn if s.isalpha()]
        if l["kind"] != "text" or not letters:
            continue
        feet = [(p[:, 0].mean(), p[:, 1].max()) for s, p in letters if not set(s) & BELOW] or \
               [(p[:, 0].mean(), p[:, 1].max()) for _, p in letters]
        line = np.polyfit(*zip(*feet), 1) if len(feet) > 4 else [0, np.median([y for _, y in feet])]
        x_high = [np.ptp(p[:, 1]) for s, p in letters if set(s) <= LOW]
        height = np.median(x_high) if x_high else 0.5 * np.median([np.ptp(p[:, 1]) for _, p in letters])
        for s, st in drawn:
            p = np.concatenate(st)
            bank[s].append([(q - [p[:, 0].min(), np.polyval(line, p[:, 0].mean())]) / height for q in st])
    for c in "cosuvwxz":  # capitals of the same shape
        bank[c.upper()] += [[p * 1.7 for p in st] for st in bank.get(c, [])]
    return bank


def other_letters():
    return lines.pools(data.load_letters()["train"])


def sentence(words, r):
    """words: {language: list, most common first}"""
    w = words["fr" if r.random() < 0.85 else "en"]
    out = [w[min(int(r.expovariate(1 / 900)), len(w) - 1)] for _ in range(r.choice([1, 2, 2, 3, 3, 4, 5]))]
    if r.random() < 0.45:
        out[0] = out[0][0].upper() + out[0][1:]
    if r.random() < 0.12:
        out = [x[0].upper() + x[1:] for x in out]
    if r.random() < 0.1:
        out[r.randrange(len(out))] = str(r.randint(0, 99))
    return " ".join(out) + r.choice([""] * 7 + [".", " ?", " !", "???", ","])


def set_line(text, own, others, r):
    """Strokes of the text, or None if nobody wrote one of the letters."""
    lines.R = lines.RECIPE
    x, out, i = 0.0, [], 0
    gap, space, shaky = r.uniform(0.05, 0.5), r.uniform(0.9, 2.2), r.uniform(0, 0.12)
    while i < len(text):
        c, st = text[i], None
        if c == " ":
            x += space * r.uniform(0.8, 1.3)
            i += 1
            continue
        for n in (3, 2):  # letters this person writes in one stroke
            if len(text[i:i + n]) == n and own.get(text[i:i + n]) and r.random() < 0.7:
                st = r.choice(own[text[i:i + n]])
                i += n
                break
        if st is None:
            i += 1
            base, accent = lines.ACC.get(c, (c, None))
            if own.get(c) and r.random() < (0.95 if len(own[c]) > 1 else 0.8):
                st, accent = r.choice(own[c]), None
            elif own.get(base) and r.random() < 0.95:
                st = r.choice(own[base])
            else:
                drawn = lines.draw_char(base, 0, r, others, 1.0)
                if not drawn:
                    return None
                st = drawn[0]
            if accent and r.random() < 0.93:  # some accents are forgotten
                st = lines.without_dot(st) if base == "i" else st
                p = np.concatenate(st)
                top = 0 if accent == "cedil" else p[:, 1].min()
                st = [*st, *lines.accent(accent, p[:, 0].mean(), top, 1.0, r)]
        st = jitter(st, r, 0.8)
        p, shift = np.concatenate(st), r.gauss(0, shaky)
        out += [q + [x - p[:, 0].min(), shift] for q in st]
        x += np.ptp(p[:, 0]) + gap * r.uniform(0.5, 1.5)
    m = np.array([[1, r.uniform(-0.05, 0.05)], [r.uniform(-0.15, 0.15), 1]])
    return [(p @ m * 40).astype(np.float32) for p in out]


def make_text(words, own, others, r):
    """(text, strokes)"""
    while True:
        text = sentence(words, r)
        if all(c in lines.ALPHABET for c in text):
            strokes = set_line(text, own, others, r)
            if strokes:
                return text, strokes
