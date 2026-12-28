# Covers: stdlib.os.chown stdlib.os.lchown stdlib.os.fchown
import os
from pathlib import Path
import posix

root = Path('owners')
root.mkdir()
item = root / 'file'
item.write_bytes(b'data')
link = root / 'link'
link.symlink_to('file')
parent = os.open(root, os.O_RDONLY | os.O_DIRECTORY)
fd = os.open(item, os.O_RDWR)
try:
    os.fchmod(fd, 0o6750)
    print(os.chown(item, -1, -1), oct(item.stat().st_mode & 0o7777))
    os.fchmod(fd, 0o6750)
    print(os.lchown(link, -1, -1), oct(item.stat().st_mode & 0o7777))
    print(os.chown(b'link', uid=-1, gid=-1, dir_fd=parent, follow_symlinks=False), oct(item.stat().st_mode & 0o7777))
    print(os.chown('link', -1, -1, dir_fd=parent), oct(item.stat().st_mode & 0o7777))
    os.fchmod(fd, 0o6740)
    print(os.fchown(fd, -1, -1), oct(os.fstat(fd).st_mode & 0o7777))
    print(os.chown(fd, -1, -1), posix.fchown(fd, -1, -1), posix.lchown(link, -1, -1))
    for path in ('missing', b'absent'):
        try:
            os.chown(path, -1, -1, dir_fd=parent)
        except OSError as exc:
            print(type(exc).__name__, exc.errno, exc.filename)
    for uid, gid in ((-2, -1), (-1, -2), (2**32, -1), (-1, 2**100), ('1', -1)):
        try:
            os.chown(item, uid, gid)
        except (OverflowError, TypeError) as exc:
            print(type(exc).__name__, str(exc))
    try:
        os.chown(fd, -1, -1, follow_symlinks=False)
    except ValueError as exc:
        print(str(exc))
    try:
        os.chown(fd, -1, -1, dir_fd=parent)
    except ValueError as exc:
        print(str(exc))
finally:
    os.close(fd)
    os.close(parent)
try:
    os.fchown(fd, -1, -1)
except OSError as exc:
    print(type(exc).__name__, exc.errno, exc.filename)


class Unchanged:
    def __index__(self):
        return -1


print(os.chown(item, Unchanged(), 2**32 - 1))
for value in (None, 1.25, 2**63, 2**63 - 1, -2**100):
    try:
        os.chown(item, value, -1)
    except (OverflowError, TypeError) as exc:
        print(type(exc).__name__, str(exc))
