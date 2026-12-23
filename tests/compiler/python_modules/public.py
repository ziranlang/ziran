from math import floor, pi as circle
__version__ = '1.2'
_hidden = 1
shown = 2


def visible():
    return _hidden + shown


def fail(x):
    return 1 // x
