# Covers: builtin.print builtin.open stdlib.pathlib
from pathlib import Path

with open('report.txt','w') as dest:
    print('α',123, sep=' / ', end='', file=dest, flush=True)
    print('next',file=dest)
    print(file=dest)
print(repr(Path('report.txt').read_text()))
