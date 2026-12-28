# Covers: stdlib.shutil.get_terminal_size stdlib.os.terminal_size
import os
import shutil
import sys
from shutil import get_terminal_size


def setenv(name, value):
    if value is None:
        os.environ.pop(name, None)
    else:
        os.environ[name] = value


for columns, lines in [(None, None), ('132', None), ('', '42'), ('no', '-1'),
                       ('0', '008'), ('+1_20', ' 33 '), ('٥٠', '８０'),
                       ('100000000000000000000', '1'), ('  ', '6.5')]:
    setenv('COLUMNS', columns)
    setenv('LINES', lines)
    size = shutil.get_terminal_size()
    print(type(size) is os.terminal_size, size.columns, size.lines, tuple(size))
    print(get_terminal_size(fallback=(73, 25)), get_terminal_size([0, 0]))

setenv('COLUMNS', '94')
setenv('LINES', '58')
print(shutil.get_terminal_size(None))
setenv('LINES', None)
for value in [None, (), (1,), (1, 2, 3), ('left', 'right')]:
    try:
        print(get_terminal_size(value))
    except TypeError as exc:
        print(type(exc).__name__, str(exc))

for func in (sys.__stdout__.fileno, sys.__stderr__.fileno, get_terminal_size):
    print(func())
    for args, kwargs in [((1, 2), {}), ((), {'bad': 1}), ((1,), {'fallback': (5, 6)})]:
        try:
            func(*args, **kwargs)
        except TypeError as exc:
            print(str(exc))
