"""Test pictures from handwriting saved by the apps.

usage: python3 crops.py SAMPLES FILE.ink...

Every block of ink of every page becomes one PNG, black on white, at the size it
has on the Kobo, and one line of SAMPLES/truth.tsv: file, kind, what is written.
Fill in the last two by hand: kind is fr, en, math or mix; formulas go between
$ signs; \\n stands for a new line; "-" as kind leaves a picture out. Lines
already filled in are kept when the script runs again.

The pictures are somebody's handwriting: do not commit them."""
import csv, os, struct, sys

from PIL import Image, ImageDraw

HIGHLIGHTER, FORMULA = 4, 8  # InkPen values that are not handwriting
MARGIN, SMOOTH = 24, 3


def load(path):
    """An .ink file (core/src/ink/ink.c) -> pages of (width, [(x, y), ...])."""
    data = open(path, 'rb').read()
    if data[:5] != b'MBINK' or data[6:7] != b'\n':
        raise ValueError(f'{path}: not an ink file')
    version, at = int(data[5:6]), 7

    def take(fmt):
        nonlocal at
        values = struct.unpack_from('<' + fmt, data, at)
        at += struct.calcsize('<' + fmt)
        return values

    pages = []
    for _ in range(take('H')[0]):
        page = []
        for _ in range(take('I')[0]):
            pen = 1
            if version == 2:
                pen = HIGHLIGHTER if take('B')[0] else 1
            elif version > 2:
                pen, _ = take('BB')
            width, = take('B')
            if pen == FORMULA:
                at += take('H')[0]
            points = [take('hhB')[:2] for _ in range(take('I')[0])]
            if points and pen not in (HIGHLIGHTER, FORMULA):
                page.append((width, points))
        pages.append(page)
    return pages


def blocks(page):
    """Strokes split where a white band crosses the page, half a letter high or more."""
    spans = sorted((min(y for _, y in p), max(y for _, y in p), i) for i, (_, p) in enumerate(page))
    if not spans:
        return []
    heights = sorted(b - a for a, b, _ in spans)
    gap = max(MARGIN, heights[len(heights) * 3 // 4] / 2)
    out, bottom = [[]], spans[0][1]
    for top, low, i in spans:
        if top - bottom > gap:
            out.append([])
        out[-1].append(i)
        bottom = max(bottom, low)
    return [[page[i] for i in sorted(b)] for b in out]


def draw(strokes):
    xs, ys = zip(*(q for _, p in strokes for q in p))
    left, top = min(xs) - MARGIN, min(ys) - MARGIN
    size = max(xs) + MARGIN - left, max(ys) + MARGIN - top
    im = Image.new('L', [SMOOTH * v for v in size], 255)
    pen = ImageDraw.Draw(im)
    for width, points in strokes:
        w = SMOOTH * width
        path = [(SMOOTH * (x - left), SMOOTH * (y - top)) for x, y in points]
        if len(path) > 1:
            pen.line(path, fill=0, width=w, joint='curve')
        for x, y in (path[0], path[-1]):
            pen.ellipse([x - w / 2, y - w / 2, x + w / 2, y + w / 2], fill=0)
    return im.resize(size, Image.LANCZOS)


def main(out, paths):
    os.makedirs(out, exist_ok=True)
    table, rows = os.path.join(out, 'truth.tsv'), {}
    if os.path.exists(table):
        with open(table, encoding='utf-8', newline='') as f:
            rows = {r[0]: r for r in csv.reader(f, delimiter='\t', quoting=csv.QUOTE_NONE)}
    for path in paths:
        name = os.path.splitext(os.path.basename(path))[0]
        for p, page in enumerate(load(path), 1):
            for b, strokes in enumerate(blocks(page), 1):
                file = f'{name}-{p}-{b}.png'
                draw(strokes).save(os.path.join(out, file))
                rows.setdefault(file, [file, '?', ''])
    with open(table, 'w', encoding='utf-8') as f:
        f.writelines('\t'.join(r) + '\n' for r in rows.values())
    print(f'{len(rows)} pictures, {sum(r[1] == "?" for r in rows.values())} still to fill in: {table}')


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2:])
