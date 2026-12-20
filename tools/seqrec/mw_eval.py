"""MathWriting test inks -> the eval file format of tools/recog/eval.c
(no symbol segmentation: class and symbol ids are -1).

usage: python3 mw_eval.py MATHWRITING_DIR OUT.bin [COUNT]"""
import os, random, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_mathwriting import read


def main():
    root, out = sys.argv[1:3]
    count = int(sys.argv[3]) if len(sys.argv) > 3 else 1000
    d = os.path.join(root, 'test')
    files = sorted(os.listdir(d))
    random.Random(3).shuffle(files)
    with open(out, 'wb') as f:
        for name in files[:count]:
            label, strokes = read(os.path.join(d, name))
            b = label.encode('utf-8')
            f.write(struct.pack('<i', len(b)) + b + struct.pack('<i', len(strokes)))
            for s in strokes:
                f.write(struct.pack('<3i', -1, -1, len(s)) + np.asarray(s, '<f4').tobytes())


if __name__ == '__main__':
    main()
