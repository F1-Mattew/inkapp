#!/usr/bin/env python3
"""Turn Math Lab ink files into SVG pictures, to read what was written.

    tools/ink2svg.py OUT_DIR FILE.ink|FOLDER...

One picture per page that has ink, named after the file:
ideas/slope/2.ink -> ideas/slope/2-p1.svg. The path says which card it was
written under (course/lesson/item). Format: core/src/ink/ink.c.
"""
import html
import pathlib
import struct
import sys

PENS = ["#000000", "#C60C30", "#EE7830", "#FFD44D", "#00985F", "#A6FF00", "#EC94CE", "#0065BD", "#8D4CF6", "#949494"]
MARKERS = ["#868686", "#FBBC05", "#FF00FF", "#00FFFF", "#00FF00"]
HIGHLIGHTER, TEXT = 4, 8


class Reader:
    def __init__(self, data):
        self.data, self.at = data, 0

    def take(self, fmt):
        values = struct.unpack_from("<" + fmt, self.data, self.at)
        self.at += struct.calcsize("<" + fmt)
        return values if len(values) > 1 else values[0]


def pages(data):
    """[[(pen, colour, width, tex, [(x, y, pressure)])]], one list per page."""
    if data[:5] != b"MBINK" or data[5:7] not in (b"3\n", b"4\n"):
        raise ValueError("not an MBINK3 or MBINK4 file")
    r = Reader(data)
    r.at = 7
    out = []
    for _ in range(r.take("H")):
        page = []
        for _ in range(r.take("I")):
            pen, colour, width = r.take("BBB")
            tex = None
            if pen == TEXT:
                n = r.take("H")
                tex = r.data[r.at:r.at + n].decode("utf-8", "replace")
                r.at += n
            page.append((pen, colour, width, tex, [r.take("hhB") for _ in range(r.take("I"))]))
        out.append(page)
    return out


def svg(page):
    xs = [x for s in page for x, _, _ in s[4]]
    ys = [y for s in page for _, y, _ in s[4]]
    x0, y0 = min(xs) - 40, min(ys) - 40
    w, h = max(xs) + 40 - x0, max(ys) + 40 - y0
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{x0} {y0} {w} {h}">',
           f'<rect x="{x0}" y="{y0}" width="{w}" height="{h}" fill="#fff"/>']
    for pen, colour, width, tex, pts in sorted(page, key=lambda s: s[0] != HIGHLIGHTER):
        if pen == TEXT:  # a converted formula: its LaTeX, in its box
            out.append(f'<text x="{pts[0][0]}" y="{(pts[0][1] + pts[-1][1]) // 2}" font-size="{width}">{html.escape(tex)}</text>')
            continue
        line = " ".join(f"{x},{y}" for x, y, _ in pts + pts[:1] * (len(pts) == 1))
        ink = MARKERS[colour % len(MARKERS)] if pen == HIGHLIGHTER else PENS[colour % len(PENS)]
        out.append(f'<polyline points="{line}" fill="none" stroke="{ink}" stroke-width="{max(width, 1)}" '
                   f'stroke-linecap="round" stroke-linejoin="round" opacity="{0.5 if pen == HIGHLIGHTER else 1}"/>')
    return "\n".join(out + ["</svg>\n"])


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    out, count = pathlib.Path(sys.argv[1]), 0
    for arg in map(pathlib.Path, sys.argv[2:]):
        root = arg if arg.is_dir() else arg.parent
        for f in sorted(arg.rglob("*.ink")) if arg.is_dir() else [arg]:
            try:
                found = pages(f.read_bytes())
            except (ValueError, struct.error) as e:
                print(f"{f}: skipped ({e})", file=sys.stderr)
                continue
            for i, page in enumerate(found, 1):
                if any(s[4] for s in page):
                    to = out / f.relative_to(root).with_name(f"{f.stem}-p{i}.svg")
                    to.parent.mkdir(parents=True, exist_ok=True)
                    to.write_text(svg([s for s in page if s[4]]), encoding="utf-8")
                    count += 1
    print(f"{count} picture(s) in {out}")


if __name__ == "__main__":
    main()
