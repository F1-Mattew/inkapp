"""LaTeX label <-> token ids for the CTC models."""
import re

TOK = re.compile(r'\\[a-zA-Z]+|\\.|[^\s]')


def tokenize(s):
    return TOK.findall(s)
