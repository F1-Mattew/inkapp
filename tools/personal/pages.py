#!/usr/bin/env python3
"""Handwritten pages of the apps, and what they say.

    pages.py sheets INK_DIR OUT_DIR              pictures of every page, each stroke with its number
    pages.py check INK_DIR ANNOTATIONS.txt       counts, and the strokes no line uses

ANNOTATIONS.txt has one line per line of writing:

    school-courses/sigma/4/1 | math | 1:0 +:1,2 \\frac:5 { 3:3 } { 4:6,7 }
    check/writing/text/1 | text | e:0 s:1 t:2,3 _ le:4

that is: the .ink file without its extension / the page, math or text, then each symbol with the numbers
of its strokes. "_" alone is a space, letters written in one stroke stay together ("le"), and a LaTeX token
without strokes stands alone; "_:!" is the _ of an index. Write what is on the paper, missing accents included.
Leave out what cannot be read, scribbles and stray dots: a stroke may be in no line, never in two.

Pages and annotations are somebody's handwriting: keep them out of this repository."""
import pathlib
import sys

import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import ink2svg


def strokes_of(ink, page):
    """[(pen, colour, width, LaTeX, points)] of one page; the numbers of the annotations are places in it."""
    return ink2svg.pages(ink.read_bytes())[page - 1]


def load(folder, path):
    """[{page, kind, text, strokes, units}], units: [(symbol, its strokes)]"""
    out, cache, seen = [], {}, set()
    for number, row in enumerate(open(path, encoding="utf-8"), 1):
        if not row.strip() or row.startswith("#"):
            continue
        page, kind, symbols = (x.strip() for x in row.split(" | "))
        name, n = page.rsplit("/", 1)
        if page not in cache:
            cache[page] = strokes_of(pathlib.Path(folder) / (name + ".ink"), int(n))
        ink, units, text, last = cache[page], [], "", ""
        for s in symbols.split():
            ids = []
            if s == "_":
                text += " "
                continue
            if s == "_:!":
                s = "_"
            elif ":" in s[1:]:
                s, numbers = s.rsplit(":", 1)
                ids = [int(i) for i in numbers.split(",")]
            for i in ids:
                if (page, i) in seen or i >= len(ink) or ink[i][0] == ink2svg.TEXT or not ink[i][4]:
                    sys.exit(f"{path}:{number}: stroke {i} is used twice, or is not ink")
                seen.add((page, i))
            text += (" " if kind == "math" and last[:1] == "\\" and s[0].isalpha() else "") + s
            last = s
            units.append((s, sorted(ids)))
        points = {i: np.array([p[:2] for p in ink[i][4]], np.float32) for _, ids in units for i in ids}
        out.append({"page": page, "kind": kind, "text": text, "strokes": [points[i] for i in sorted(points)],
                    "units": [(s, [points[i] for i in ids]) for s, ids in units], "ids": sorted(points)})
    return out


def sheets(folder, out):
    from PIL import Image, ImageDraw, ImageFont
    font, folder, out, count = ImageFont.load_default(18), pathlib.Path(folder), pathlib.Path(out), 0
    for f in sorted(folder.rglob("*.ink")):
        for n, page in enumerate(ink2svg.pages(f.read_bytes()), 1):
            ink = [(i, s[4]) for i, s in enumerate(page) if s[4] and s[0] != ink2svg.TEXT]
            if not ink:
                continue
            xs, ys = zip(*((x, y) for _, pts in ink for x, y, _ in pts))
            left, top = min(xs) - 30, min(ys) - 50
            im = Image.new("RGB", (max(max(xs) - left + 30, 560), max(ys) - top + 30), "white")
            pen = ImageDraw.Draw(im)
            name = f"{f.relative_to(folder).with_suffix('').as_posix()}/{n}"
            pen.text((4, 2), name, fill="blue", font=font)
            for _, pts in ink:
                path = [(x - left, y - top) for x, y, _ in pts]
                pen.line(path + path[-1:], fill="black", width=3)
                pen.ellipse([path[0][0] - 2, path[0][1] - 2, path[0][0] + 2, path[0][1] + 2], fill="black")
            for i, pts in ink:
                pen.text((pts[0][0] - left - 6, pts[0][1] - top - 22), str(i), fill="red", font=font)
            out.mkdir(parents=True, exist_ok=True)
            im.save(out / (name.replace("/", "_") + ".png"))
            count += 1
    print(f"{count} pages in {out}")


def check(folder, path):
    lines = load(folder, path)
    for kind in ("text", "math"):
        some = [l for l in lines if l["kind"] == kind]
        print(f"{kind}: {len(some)} lines, {sum(len(l['ids']) for l in some)} strokes, {len({l['page'] for l in some})} pages")
    folder = pathlib.Path(folder)
    for f in sorted(folder.rglob("*.ink")):
        for n, page in enumerate(ink2svg.pages(f.read_bytes()), 1):
            name = f"{f.relative_to(folder).with_suffix('').as_posix()}/{n}"
            used = {i for l in lines if l["page"] == name for i in l["ids"]}
            free = [i for i, s in enumerate(page) if s[4] and s[0] != ink2svg.TEXT and i not in used]
            if free:
                print(f"{name}: {'nothing annotated' if not used else 'in no line: ' + ', '.join(map(str, free))}")


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] not in ("sheets", "check"):
        sys.exit(__doc__)
    {"sheets": sheets, "check": check}[sys.argv[1]](*sys.argv[2:])
