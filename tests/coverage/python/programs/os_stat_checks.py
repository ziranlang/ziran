# Covers: stdlib.os.stat stdlib.os.lstat stdlib.os.fstat stdlib.os.stat_result stdlib.os.chmod stdlib.os.symlink stdlib.os.link
import os
from pathlib import Path

os.mkdir('tree')
with open('tree/file', 'wb') as f:
    f.write(b'content')
    f.flush()
    first = os.fstat(f.fileno())
    print(isinstance(first, os.stat_result), len(first), first.st_size, first[6])
    print(os.stat(f.fileno()).st_ino == first.st_ino)
os.chmod('tree/file', 0o640)
os.link('tree/file', 'tree/alias')
os.symlink('file', 'tree/ref')
for path in (Path('tree/file'), 'tree/ref', b'tree/alias'):
    st = os.stat(path)
    print(st.st_size, st.st_mode & 0o777, st.st_nlink, st.st_ino == first.st_ino)
    print(st[0] == st.st_mode, st[1] == st.st_ino, st[6] == st.st_size)
    print(type(st.st_mtime).__name__, st.st_mtime_ns // 1000000000 == st[8])
    print(os.lstat(path).st_ino == os.stat(path, follow_symlinks=False).st_ino)
print(os.lstat('tree/ref').st_ino != first.st_ino, os.lstat('tree/ref').st_size)
os.unlink('tree/file')
try:
    os.stat('tree/ref')
except FileNotFoundError as error:
    print(type(error).__name__)
print(os.stat('tree/alias').st_nlink)
for path in (b'bad\xff', "has'quote", b'\tname', '雪'):
    try:
        os.lstat(path)
    except FileNotFoundError as error:
        print(error.errno, error.filename, str(error))
try:
    os.fstat(-1)
except OSError as error:
    print(error.errno, error.filename, str(error))
