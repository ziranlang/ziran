# Covers: stdlib.contextlib
# Calls: stdlib.contextlib.chdir
from contextlib import chdir
from pathlib import Path
import os

start = os.getcwd()
os.mkdir('work')
os.mkdir('work/work')
manager = chdir(path=Path('work'))
with manager as result:
    first = os.getcwd()
    print(result, first.endswith('/work'))
    try:
        with manager:
            print(os.getcwd().endswith('/work/work'))
            with open('test', 'w') as f:
                f.write('saved')
            raise LookupError('inner')
    except LookupError as exc:
        print(exc, os.getcwd() == first)
    with chdir(b'work'):
        with open('test') as f:
            print(f.read())
    print(os.getcwd() == first)
print(os.getcwd() == start)
try:
    with chdir('missing'):
        print('unexpected')
except FileNotFoundError as exc:
    print(type(exc).__name__, os.getcwd() == start)
os.remove('work/work/test')
os.rmdir('work/work')
os.rmdir('work')
