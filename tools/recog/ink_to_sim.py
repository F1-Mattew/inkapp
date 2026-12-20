"""Print simulator `pen` commands that write a CROHME expression on screen.

usage: python3 ink_to_sim.py FILE.inkml X Y W H
The writing is scaled to fit the box (keeping its shape)."""
import sys

import inkml
from prepare import order_key


def main():
    path, bx, by, bw, bh = sys.argv[1], *map(int, sys.argv[2:6])
    _, strokes, _ = inkml.read(path)
    ids = [t for t in sorted(strokes, key=order_key) if strokes[t]]
    pts = [p for t in ids for p in strokes[t]]
    x0 = min(p[0] for p in pts)
    x1 = max(p[0] for p in pts)
    y0 = min(p[1] for p in pts)
    y1 = max(p[1] for p in pts)
    s = min(bw / max(x1 - x0, 1e-9), bh / max(y1 - y0, 1e-9))
    for t in ids:
        out, last = [], None
        for x, y in strokes[t]:
            q = (round(bx + (x - x0) * s), round(by + (y - y0) * s))
            if q != last:
                out.append('%d %d' % q)
                last = q
        if len(out) == 1:
            out.append(out[0])
        print('pen ' + ' '.join(out))


if __name__ == '__main__':
    main()
