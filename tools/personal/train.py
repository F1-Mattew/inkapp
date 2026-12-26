#!/usr/bin/env python3
"""Teach the readers of the app one person's hand (README.md).

    train.py general MATHWRITING CROHME               once: formulas of other people, kept in build/personal/
    train.py math cross INK ANNOTATIONS [FOLD]        trains without some pages, reads them, for each fold
    train.py math score INK ANNOTATIONS               reads them again with the models of cross
    train.py math final INK ANNOTATIONS OUT.seq       trains on every page
    train.py ppocr|pylaia cross INK ANNOTATIONS [FOLD]
    train.py ppocr|pylaia final INK ANNOTATIONS OUT.pt    weights for tools/executorch/convert_line.py
    train.py text score INK ANNOTATIONS               the vote of both, once their folds are trained

Text needs, in build/personal/: ppocr/ and pylaia/, the folders convert_line.py names, and rimes-train.parquet
and rimes-validation.parquet (huggingface.co/datasets/Teklia/RIMES-2011-line)."""
import ctypes as C
import io
import math
import os
import pathlib
import pickle
import random
import re
import subprocess
import sys
import time
import unicodedata
import zlib

import numpy as np
import torch
import torch.nn.functional as F

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
WORK = ROOT / "build" / "personal"
MODELS = ROOT / "core" / "models"
sys.path[:0] = [str(HERE), str(HERE.parent / "seqrec"), str(HERE.parent / "executorch"), str(HERE.parent / "recog")]
import convert_line
import data
import ink
import model
import pages
import synth
from score import norm as same_formula

FOLDS = {"math": 5, "ppocr": 4, "pylaia": 4}
SHAPE = {"ppocr": convert_line.PPOCR_SHAPE, "pylaia": convert_line.PYLAIA_SHAPE}
NET = {"ppocr": convert_line.PPOCR, "pylaia": convert_line.PyLaia}


# ---- the C code of the app -----------------------------------------------------------------------

def library():
    so = WORK / f"reader-{os.getpid()}.so"
    WORK.mkdir(parents=True, exist_ok=True)
    src = ROOT / "core" / "src"
    files = [p for d in ("recog", "util") for p in sorted((src / d).glob("*.c")) if p.name != "lines.c"]
    subprocess.run(["cc", "-O2", "-std=c11", "-D_GNU_SOURCE", "-shared", "-fPIC", "-o", so, HERE / "reader.c", *files, "-lm"], check=True)
    lib = C.CDLL(str(so))
    so.unlink()
    lib.reader_picture.restype = lib.reader_agree.restype = lib.lex_new.restype = C.c_void_p
    lib.lex_add_file.argtypes = [C.c_void_p, C.c_char_p, C.c_float]
    return lib


LIB = library()
LIBC = C.CDLL(None)
LIBC.free.argtypes = [C.c_void_p]
address = lambda a: a.ctypes.data_as(C.c_void_p)


def flat(strokes):
    return np.concatenate(strokes).astype("<f4"), np.array([len(s) for s in strokes], np.int32)


def picture(strokes, shape):
    """What a reader of pictures gets: bytes, 0 paper, 255 ink."""
    (xy, n), width, s = flat(strokes), C.c_int(), np.array(shape, np.int32)
    p = LIB.reader_picture(address(xy), address(n), len(n), address(s), C.byref(width))
    out = np.ctypeslib.as_array(C.cast(p, C.POINTER(C.c_float)), (shape[0], width.value))
    out = (out * 255 + 0.5).astype(np.uint8)
    LIBC.free(p)
    return out


def ordered(strokes):
    xy, n = flat(strokes)
    out, count = np.zeros_like(xy), np.zeros_like(n)
    LIB.reader_order(address(xy), address(n), len(n), address(out), address(count))
    return np.split(out, np.cumsum(count)[:-1])


def words_list():
    lx = LIB.lex_new()
    for l, boost in (("fr", 1.0), ("en", 0.0)):
        LIB.lex_add_file(lx, str(MODELS / f"lexicon-{l}.txt").encode(), boost)
    return lx


def agree(a, b, lexicon):
    tok = (C.c_char_p * (len(convert_line.ALPHABET) + 1))(b"", *(c.encode() for c in convert_line.ALPHABET))
    a, b = (np.ascontiguousarray(x, np.float32) for x in (a, b))
    p = LIB.reader_agree(tok, len(tok), address(a), len(a), address(b), len(b), C.c_void_p(lexicon))
    text = C.string_at(p).decode("utf-8", "replace")
    LIBC.free(p)
    return text


# ---- folds: a page is read only by a model that never saw it -------------------------------------

def folds(annotated, n):
    """{page: fold}; the same exercise done twice stays together."""
    group = lambda l: l["page"].removeprefix("review/").rsplit("/", 1)[0]
    names = sorted({group(l) for l in annotated})
    random.Random(7).shuffle(names)
    return {l["page"]: names.index(group(l)) % n for l in annotated}


def show(title, before, after, same):
    good = lambda read: sum(same(a) == same(b) for a, b in read)
    print(f"{title}: exactly right {good(before)} -> {good(after)} of {len(after)}, "
          f"characters {model.score(before)[1]:.1f}% -> {model.score(after)[1]:.1f}%")


# ---- formulas ------------------------------------------------------------------------------------

def _formula(path):
    r = data.read_crohme(path)
    return (data.as_mathwriting(r[0]), r[1]) if r and r[0] and r[1] else None


def general(mathwriting, crohme):
    """Other people's formulas: some to train with, so that the model keeps what it knows, some to check it."""
    from multiprocessing import Pool
    r = random.Random(3)
    hand = r.sample(data.files(f"{mathwriting}/train"), 24000)
    held = [p for p in data.files(crohme) if "TrainINKML_2013" in p and zlib.crc32(os.path.basename(p).encode()) % 10 == 0]
    train = [p for p in data.files(crohme) if re.search("TrainINKML_2013|trainData_2012|MatricesTrain", p)]
    with Pool() as p:
        out = {"mathwriting": p.map(data._mathwriting, hand, chunksize=200),
               "crohme": [x for x in p.map(data._crohme, train, chunksize=100) if x],
               "test": {"CROHME": [x for x in p.map(_formula, held) if x][:600],
                        "MathWriting": p.map(data.read_mathwriting, data.files(f"{mathwriting}/test")[:600])}}
    WORK.mkdir(parents=True, exist_ok=True)
    with open(WORK / "general.pkl", "wb") as f:
        pickle.dump(out, f)


def train_math(annotated, seed, out, made=8000, repeat=20, hand=12000, crohme=6000, lr=4e-4):
    random.seed(seed), np.random.seed(seed), torch.manual_seed(seed)
    r = random.Random(seed)
    own, others = synth.own_symbols(annotated), synth.other_symbols(r)
    with open(WORK / "general.pkl", "rb") as f:
        rest = pickle.load(f)
    samples = [(ink.features(ordered(st)), tex) for tex, st in (synth.make_formula(own, others, r) for _ in range(made))]
    samples += [(ink.features(ordered(l["strokes"])), l["text"]) for l in annotated if l["kind"] == "math"] * repeat
    samples += r.sample(rest["mathwriting"], hand) + r.sample(rest["crohme"], min(crohme, len(rest["crohme"])))
    net = model.load_seq(MODELS / "math.seq")
    model.train(net, 1, lambda _: samples, lr, save=str(out) + ".pt")
    model.save_seq(net, str(out))


def score_math(annotated):
    mine = [l for l in annotated if l["kind"] == "math"]
    fold, app = folds(mine, FOLDS["math"]), str(MODELS / "math.seq")
    tidy = lambda s: s.replace(" ", "")
    asked = [(l["text"], ordered(l["strokes"])) for l in mine]
    before, after = model.read_lines(app, asked), [None] * len(mine)
    for k in range(FOLDS["math"]):
        at = [i for i, l in enumerate(mine) if fold[l["page"]] == k]
        for i, read in zip(at, model.read_lines(str(WORK / f"math-{k}.seq"), [asked[i] for i in at])):
            after[i] = read
    show("Your formulas, on pages never seen", before, after, tidy)
    for (a, b), (_, c) in zip(before, after):
        if tidy(a) != tidy(b) or tidy(a) != tidy(c):
            print(f"  {a}   before {b}   now {c}")
    with open(WORK / "general.pkl", "rb") as f:
        for name, test in pickle.load(f)["test"].items():
            both = [model.read_lines(m, test) for m in (app, str(WORK / "math-0.seq"))]
            show(f"Other people, {name}", *both, same_formula)


# ---- text ----------------------------------------------------------------------------------------

NUMBER = {c: i + 1 for i, c in enumerate(convert_line.ALPHABET)}
tokens = lambda text: [NUMBER[c] for c in text] if all(c in NUMBER for c in text) else None


def scan(png, shape):
    """A scanned line as our own pictures: ink on black, at the height of the reader."""
    from PIL import Image
    im = Image.open(io.BytesIO(png)).convert("L")
    height, widest, grey, _, stretch = shape[:5]
    width = max(32, min(widest - grey, round(im.width * height / im.height * stretch / 100)))
    a = 255 - np.asarray(im.resize((width, height), Image.BILINEAR), np.float32)
    paper = np.median(a)
    a = np.clip((a - paper) / max(np.percentile(a, 99.5) - paper, 38), 0, 1)
    out = np.full((height, (width + grey + 7) // 8 * 8), 128 if grey else 0, np.uint8)
    out[:, :width] = a * 255
    return out


def rimes(part, n, seed, shape):
    import pyarrow.parquet as pq
    t = pq.read_table(WORK / f"rimes-{part}.parquet")
    return [(scan(t["image"][i].as_py()["bytes"], shape), t["text"][i].as_py())
            for i in random.Random(seed).sample(range(t.num_rows), n)]


def scores(kind, net, x):
    """(lines, steps, characters), log-probabilities"""
    if kind == "ppocr":
        h = net.head(net.body((1 - 2 * x).repeat(1, 3, 1, 1)).last_hidden_state).last_hidden_state
    else:
        h = net.rnn(net.cnn(x).permute(0, 3, 1, 2).flatten(2))[0]
    return torch.log_softmax(net.out(h), -1)


def train_text(kind, annotated, seed, out, made=1000, lr=3e-4, widest=1500):
    random.seed(seed), np.random.seed(seed), torch.manual_seed(seed)
    torch.set_flush_denormal(True)
    r, shape = random.Random(seed), SHAPE[kind]
    own, others = synth.own_letters(annotated), synth.other_letters()
    words = {l: [w.split()[0] for w in open(MODELS / f"lexicon-{l}.txt", encoding="utf-8")][:4000] for l in ("fr", "en")}
    samples = []
    for _ in range(made):
        text, strokes = synth.make_text(words, own, others, r)
        samples.append((picture(strokes, shape), text))
    for _ in range(max(1, made // 160)):
        samples += [(picture(synth.jitter(l["strokes"], r), shape), l["text"]) for l in annotated if l["kind"] == "text"]
    samples += rimes("train", made // 2, seed, shape)
    samples = [(p, tokens(t)) for p, t in samples if tokens(t) and len(t) * 10 < p.shape[1] <= widest]
    samples.sort(key=lambda s: s[0].shape[1] + r.random() * 60)
    batches = [samples[i:i + 6] for i in range(0, len(samples), 6)]
    r.shuffle(batches)
    net = NET[kind](str(WORK / kind)).eval()  # the batch norms stay as they are
    opt, start, losses = torch.optim.AdamW(net.parameters(), lr=lr, weight_decay=1e-4), time.time(), []
    for i, batch in enumerate(batches):
        done = (i + 1) / len(batches)
        opt.param_groups[0]["lr"] = lr * min(1, done / 0.08) * (1 + math.cos(math.pi * done)) / 2
        x = np.full((len(batch), 1, shape[0], max(p.shape[1] for p, _ in batch)), 0.5 if shape[2] else 0, np.float32)
        for k, (p, _) in enumerate(batch):
            x[k, 0, :, :p.shape[1]] = p.astype(np.float32) / 255
        lp = scores(kind, net, torch.from_numpy(x))
        steps = torch.tensor([min(lp.shape[1], p.shape[1] // 8) for p, _ in batch])
        loss = F.ctc_loss(lp.transpose(0, 1), torch.tensor([c for _, y in batch for c in y]), steps,
                          torch.tensor([len(y) for _, y in batch]), zero_infinity=True)
        opt.zero_grad()
        loss.backward()
        torch.nn.utils.clip_grad_norm_(net.parameters(), 1.0)
        opt.step()
        losses.append(loss.item())
        if i % 50 == 49:
            print(f"{i + 1}/{len(batches)}, loss {np.mean(losses[-50:]):.3f}, {time.time() - start:.0f} s", flush=True)
    torch.save(net.state_dict(), out)


@torch.no_grad()
def read_with(kind, weights, pictures):
    net = NET[kind](str(WORK / kind)).eval()
    if weights:
        net.load_state_dict(torch.load(weights))
    return [scores(kind, net, torch.from_numpy(p.astype(np.float32) / 255)[None, None])[0].numpy() for p in pictures]


def score_text(annotated, others=150):
    mine = [l for l in annotated if l["kind"] == "text"]
    fold, lexicon = folds(mine, FOLDS["ppocr"]), words_list()
    before, after, rest = {}, {}, {}
    for kind in NET:
        pics = [picture(l["strokes"], SHAPE[kind]) for l in mine]
        before[kind], after[kind] = read_with(kind, None, pics), [None] * len(mine)
        for k in range(FOLDS[kind]):
            at = [i for i, l in enumerate(mine) if fold[l["page"]] == k]
            for i, lp in zip(at, read_with(kind, WORK / f"{kind}-{k}.pt", [pics[i] for i in at])):
                after[kind][i] = lp
        test = rimes("validation", others, 9, SHAPE[kind])
        rest[kind] = [read_with(kind, w, [p for p, _ in test]) for w in (None, WORK / f"{kind}-0.pt")]
    vote = lambda s, truth: [(t, agree(a, b, lexicon)) for t, a, b in zip(truth, s["ppocr"], s["pylaia"])]
    truth = [l["text"] for l in mine]
    a, b = vote(before, truth), vote(after, truth)
    plain = lambda s: "".join(c for c in unicodedata.normalize("NFD", s.lower()) if not unicodedata.combining(c))
    show("Your lines, on pages never seen", a, b, lambda s: s)
    show("the same, accents and capitals aside", a, b, plain)
    for (t, x), (_, y) in zip(a, b):
        print(f"  {t}   before {x}   now {y}")
    truth = [t for _, t in test]
    show("Other people, RIMES", *(vote({k: rest[k][i] for k in rest}, truth) for i in (0, 1)), lambda s: s)


def main(what, how, *args):
    if what == "general":
        return general(how, *args)
    annotated = pages.load(args[0], args[1])
    if how == "score":
        return score_math(annotated) if what == "math" else score_text(annotated)
    teach = train_math if what == "math" else lambda a, seed, out: train_text(what, a, seed, out)
    if how == "final":
        return teach(annotated, 99, args[2])
    kind = "math" if what == "math" else "text"
    fold = folds([l for l in annotated if l["kind"] == kind], FOLDS[what])
    for k in [int(args[2])] if len(args) > 2 else range(FOLDS[what]):
        out = WORK / f"{what}-{k}.{'seq' if what == 'math' else 'pt'}"
        teach([l for l in annotated if fold.get(l["page"]) != k], k, out)
    if what == "math" and len(args) < 3:
        score_math(annotated)


if __name__ == "__main__":
    if len(sys.argv) < 4 or sys.argv[1] not in ("general", "math", "text", *NET):
        sys.exit(__doc__)
    torch.set_num_threads(int(os.environ.get("THREADS", os.cpu_count())))
    main(*sys.argv[1:])
