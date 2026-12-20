"""Read CROHME InkML files: strokes, symbol groups (label + stroke ids), LaTeX truth."""
import re
import xml.etree.ElementTree as ET

NS = '{http://www.w3.org/2003/InkML}'


def _trace_points(text):
    pts = []
    for p in text.strip().split(','):
        v = p.split()
        if len(v) >= 2:
            pts.append((float(v[0]), float(v[1])))
    return pts


def read(path):
    """Returns (latex, strokes{id: [(x,y)]}, symbols[(label, [ids])]) or None."""
    try:
        root = ET.parse(path).getroot()
    except ET.ParseError:
        return None
    latex = ''
    for a in root.findall(NS + 'annotation'):
        if a.get('type') == 'truth':
            latex = (a.text or '').strip()
    strokes = {}
    for t in root.findall(NS + 'trace'):
        strokes[t.get('id')] = _trace_points(t.text or '')
    symbols = []
    top = root.find(NS + 'traceGroup')
    if top is None:
        return None
    for g in top.findall(NS + 'traceGroup'):
        lab = g.find(NS + 'annotation')
        ids = [v.get('traceDataRef') for v in g.findall(NS + 'traceView')]
        if lab is None or not ids:
            continue
        symbols.append((lab.text.strip(), ids))
    return latex, strokes, symbols
