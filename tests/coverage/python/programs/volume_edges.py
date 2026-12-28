# Covers: stdlib.os.statvfs stdlib.os.fstatvfs stdlib.os.chown
import os
import posix

class Fd:
    def __init__(self, value):
        self.value = value
    def __index__(self):
        return self.value

class BytePath:
    def __fspath__(self):
        return b'mark-\xff'

print(os.statvfs_result is posix.statvfs_result)
fd = os.open(BytePath(), os.O_CREAT | os.O_RDWR)
try:
    for path in [BytePath(), b'mark-\xff', os.fsdecode(BytePath()), Fd(fd)]:
        print(os.statvfs(path).f_fsid == os.fstatvfs(Fd(fd)).f_fsid)
    os.unlink(BytePath())
    print(os.fstatvfs(fd).f_blocks > 0)
finally:
    os.close(fd)
for path in [b'mark-\xff', BytePath(), '', b'', 'str\0bad', 1.0, Fd(2**31), 2**100, -2**100]:
    try:
        os.statvfs(path)
    except (ValueError, OSError, OverflowError, TypeError) as e:
        print(type(e).__name__, str(e))
for arg in (1.5, 2147483648, -2147483649, 2**100, -2**100):
    try:
        os.chown(arg, -1, -1)
    except (ValueError, OSError, OverflowError, TypeError) as e:
        print(type(e).__name__, str(e))
for fn in (os.statvfs, os.fstatvfs):
    for value in (Fd(-1), Fd(-2), Fd(fd), Fd('bad')):
        try:
            fn(value)
        except (TypeError, OSError) as exc:
            print(type(exc).__name__, getattr(exc, 'errno', None))
