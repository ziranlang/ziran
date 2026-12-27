# Covers: stdlib.os.scandir stdlib.os.DirEntry stdlib.os.fspath stdlib.os.stat stdlib.os.lstat
# Calls: stdlib.os.DirEntry.inode stdlib.os.DirEntry.is_dir stdlib.os.DirEntry.is_file stdlib.os.DirEntry.is_symlink stdlib.os.DirEntry.is_junction stdlib.os.DirEntry.stat
import os
from pathlib import Path

os.makedirs('scan/subdir')
with open('scan/item', 'wb') as file:
    file.write(b'bytes')
os.symlink('item', 'scan/shortcut')
os.symlink('subdir', 'scan/ref')
os.symlink('missing', 'scan/broken')
with os.scandir(Path('scan')) as entries:
    rows = []
    for item in entries:
        meta = item.stat(follow_symlinks=False)
        rows.append((os.fspath(item), isinstance(item, os.DirEntry), item.is_file(), item.is_dir(),
                     item.is_symlink(), item.is_junction(), item.is_dir(follow_symlinks=False),
                     item.is_file(follow_symlinks=False), item.inode() == os.lstat(item.path).st_ino,
                     meta is item.stat(follow_symlinks=False), item.inode() == meta.st_ino))
        if item.is_file():
            print(item.stat().st_size, item.stat().st_ino == os.stat('scan/item').st_ino)
    print(sorted(rows))
print(entries.close(), list(entries))
with os.scandir('scan') as entries:
    print(isinstance(next(entries), os.DirEntry))
print(list(entries))
