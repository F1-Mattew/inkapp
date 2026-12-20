"""The symbols the recogniser knows, as LaTeX tokens (CROHME symbol set,
without whole words like \\sin that the layout step rebuilds from letters)."""

CLASSES = [
    '0', '1', '2', '3', '4', '5', '6', '7', '8', '9',
    'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o',
    'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z',
    'A', 'B', 'C', 'E', 'F', 'G', 'H', 'I', 'L', 'M', 'N', 'P', 'R', 'S', 'T',
    'V', 'X', 'Y',
    '+', '-', '=', '\\times', '\\div', '\\pm', '/', '<', '>', '\\leq', '\\geq',
    '\\neq', '\\rightarrow', '(', ')', '[', ']', '\\{', '\\}', '|', '!', '.',
    ',', '\\prime', '\\ldots', '\\sqrt', '\\int', '\\sum', '\\infty',
    '\\alpha', '\\beta', '\\gamma', '\\theta', '\\pi', '\\phi', '\\sigma',
    '\\mu', '\\lambda', '\\Delta', '\\in', '\\forall', '\\exists',
    'junk',
]

ALIAS = {'\\lt': '<', '\\gt': '>'}
