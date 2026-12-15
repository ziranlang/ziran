# Covers: stdlib.getopt
from getopt import gnu_getopt

argv = ['one', '-a', '-', '--out', '-b', 'two', '-ab3', '--', '-c']
print(gnu_getopt(argv, 'ab:', ['output=']))
print(gnu_getopt(argv, '+ab:', ['output=']))
print(gnu_getopt(['--name', 'a', 'x', '--name=bb'], '', 'name='))
print(gnu_getopt(('-x', 'a', '-x'), 'x'))
print(gnu_getopt(['-a', '-b', 'text', 'pos', '-a'], '+ab:'))
