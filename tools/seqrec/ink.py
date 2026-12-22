"""Ink preprocessing shared by training and the C runtime (core/src/recog/seq.c).

Any change here must be mirrored in seq.c; tests/test_main.c checks both agree
on a fixed ink (tools/seqrec/golden.py writes the expected values).

Steps:
1. Drop repeated points.
2. Scale: divide by the median over strokes of max(width, height); strokes
   smaller than 1/20 of the largest stroke (dots) are ignored for the median.
3. Resample each stroke at a fixed arc-length step (STEP normalised units).
4. Features per point: dx, dy (from the previous point, pen jumps included,
   clipped to +-CLIP), pen-down flag (1 on the first point of a stroke), and
   y relative to the median y (clipped to +-CLIP).
"""
import numpy as np

STEP = 0.15
CLIP = 8.0
NFEAT = 4


def features(strokes):
    """strokes: list of (N,2) arrays (x right, y down). Returns (T,4) float32."""
    st = []
    for s in strokes:
        s = np.asarray(s, dtype=np.float64)
        if len(s) == 0:
            continue
        keep = np.ones(len(s), bool)
        keep[1:] = np.any(s[1:] != s[:-1], axis=1)
        st.append(s[keep])
    if not st:
        return np.zeros((0, NFEAT), np.float32)
    ext = np.array([max(np.ptp(s[:, 0]), np.ptp(s[:, 1])) for s in st])
    big = ext[ext >= ext.max() / 20.0]
    scale = float(np.median(big)) if len(big) else 0.0
    if scale <= 0:
        scale = 1.0
    out = []
    for s in st:
        s = s / scale
        if len(s) == 1:
            out.append((s, True))
            continue
        seg = np.sqrt(((s[1:] - s[:-1]) ** 2).sum(1))
        cum = np.concatenate([[0.0], np.cumsum(seg)])
        n = int(cum[-1] / STEP)
        t = np.arange(n + 1) * STEP
        if cum[-1] - t[-1] > STEP * 0.5:
            t = np.append(t, cum[-1])
        x = np.interp(t, cum, s[:, 0])
        y = np.interp(t, cum, s[:, 1])
        out.append((np.stack([x, y], 1), True))
    pts = np.concatenate([p for p, _ in out])
    pen = np.zeros(len(pts))
    i = 0
    for p, _ in out:
        pen[i] = 1.0
        i += len(p)
    d = np.zeros_like(pts)
    d[1:] = pts[1:] - pts[:-1]
    ymed = np.median(pts[:, 1])
    f = np.stack([d[:, 0], d[:, 1], pen, pts[:, 1] - ymed], 1)
    f[:, [0, 1, 3]] = np.clip(f[:, [0, 1, 3]], -CLIP, CLIP)
    return f.astype(np.float32)
