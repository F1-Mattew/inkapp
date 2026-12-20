"""Score eval output: exact match after normalising spacing and braces.

usage: eval ... | python3 score.py [N_EXAMPLES_TO_SHOW]"""
import re
import sys

ALIAS = [('\\lt', '<'), ('\\gt', '>'), ('\\cdots', '\\ldots'), ('\\ldots', '...'), ('\\left', ''), ('\\right', ''),
         ('\\Bigg', ''), ('\\Big', ''), ('\\bigg', ''), ('\\big', ''), ('\\mbox', ''),
         ('\\cdot', '\\times'), ('\\limits', ''), ('^{}', ''), ('_{}', '')]


def norm(s):
    s = s.strip().strip('$')
    for a, b in ALIAS:
        s = s.replace(a, b)
    s = s.replace(' ', '')
    s = s.replace('^{}', '').replace('_{}', '')
    s = s.replace('{', '').replace('}', '')
    return s


def main():
    show = int(sys.argv[1]) if len(sys.argv) > 1 else 0
    n = ok = 0
    bad = []
    for line in sys.stdin:
        if '\t' not in line:
            continue
        t, r = line.rstrip('\n').split('\t', 1)
        if r == 'SKIP':
            continue
        n += 1
        if norm(t) == norm(r):
            ok += 1
        else:
            bad.append((t, r))
    print('%d/%d exact (%.1f%%)' % (ok, n, 100.0 * ok / max(n, 1)))
    for t, r in bad[:show]:
        print('  truth:', t)
        print('  got:  ', r)


if __name__ == '__main__':
    main()
