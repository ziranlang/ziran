# Covers: stdlib.os.walk stdlib.os.fwalk stdlib.os.open stdlib.os.close stdlib.os.stat stdlib.os.fstat
import os
from pathlib import Path

os.makedirs('tree/a/b')
os.makedirs('tree/c')
with open('tree/a/data', 'wb') as f:
    f.write(b'1234')
os.symlink('a', 'tree/link')
os.symlink('missing', 'tree/dangling')
for root, dirs, files in os.walk(Path('tree')):
    dirs.sort()
    print(root, dirs, sorted(files))
    if 'c' in dirs:
        dirs.remove('c')
print(sorted((r, sorted(d), sorted(f)) for r, d, f in os.walk(b'tree', followlinks=True)))
print([r for r, d, f in os.walk('tree/a', topdown=False)])
for root, dirs, files, fd in os.fwalk('tree'):
    dirs.sort()
    print(root, dirs, sorted(files), os.fstat(fd).st_ino == os.stat(root).st_ino)
    if 'data' in files:
        print(os.stat('data', dir_fd=fd).st_size)
parent = os.open('tree', os.O_RDONLY | os.O_DIRECTORY)
walk = os.fwalk(b'a', dir_fd=parent, topdown=False)
for root, dirs, files, fd in walk:
    print(root, sorted(dirs), sorted(files), os.fstat(fd).st_ino == os.stat(root, dir_fd=parent).st_ino)
print(os.close(parent))
walk = os.fwalk('tree/a')
root, dirs, files, fd = next(walk)
print(root, walk.close(), list(walk))
try:
    os.fstat(fd)
except OSError as e:
    print(e.errno)
def report(e):
    print(type(e).__name__, e.errno, e.filename)
for path in ('missing', 'tree/a/data'):
    print(list(os.walk(path, onerror=report)))
try:
    next(os.fwalk('missing'))
except FileNotFoundError as e:
    report(e)

def stop(e):
    report(e)
    raise RuntimeError('stop')

walk = os.fwalk('tree', onerror=stop)
root, dirs, files, fd = next(walk)
dirs.insert(0, 'absent')
try:
    next(walk)
except RuntimeError as e:
    print(str(e), list(walk))
try:
    os.fstat(fd)
except OSError as e:
    print(e.errno)
for root, dirs, files in os.walk('tree'):
    print(root)
    if root == 'tree':
        dirs[:] = ['new', 'c']
        os.mkdir('tree/new')
        os.rename('tree/c', 'tree/moved')
        os.symlink('moved', 'tree/c')
