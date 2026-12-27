# Covers: stdlib.os.open stdlib.os.close stdlib.os.dup stdlib.os.dup2 stdlib.os.closerange stdlib.os.lseek stdlib.os.read stdlib.os.write stdlib.os.pread stdlib.os.pwrite stdlib.os.fstat stdlib.os.get_inheritable stdlib.os.set_inheritable stdlib.os.get_blocking stdlib.os.set_blocking stdlib.os.isatty stdlib.os.strerror
import os
from pathlib import Path

fd = os.open(Path('data'), os.O_CREAT | os.O_RDWR | os.O_EXCL, 0o640)
print(os.get_inheritable(fd), os.get_blocking(fd), os.isatty(fd))
print(os.write(fd, b'abcdefgh'), os.lseek(fd, 1, os.SEEK_SET))
other = os.dup(fd)
print(os.read(other, 2), os.lseek(fd, 0, os.SEEK_CUR))
print(os.pread(other, 2, 5), os.pwrite(fd, bytearray(b'XY'), 1), os.read(fd, 2))
print(os.set_blocking(fd, False), os.get_blocking(other), os.set_blocking(other, True))
print(os.set_inheritable(fd, True), os.get_inheritable(fd), os.get_inheritable(other))
print(os.dup2(fd, other, inheritable=False) == other, os.get_inheritable(other))
print(os.dup2(fd, other) == other, os.get_inheritable(other))
print(os.lseek(fd, -2, os.SEEK_END), os.read(other, 9), os.read(fd, 1))
print(os.close(fd), os.fstat(other).st_size, os.closerange(other, other + 1))
for op in (lambda: os.close(other), lambda: os.open('data', os.O_CREAT | os.O_EXCL),
           lambda: os.open(b'missing', os.O_RDONLY), lambda: os.read(-1, 1)):
    try:
        op()
    except OSError as error:
        print(type(error).__name__, error.errno, os.strerror(error.errno), error.filename)
with open('data', 'rb') as stream:
    print(stream.read())
with open('data', 'w+b') as stream:
    stream.write(b'hello')
    stream.flush()
    fd = stream.fileno()
    print(os.get_inheritable(fd), os.lseek(fd, 0, os.SEEK_CUR), os.fstat(fd).st_size)
    dup = os.dup(fd)
    print(os.write(dup, b'XY'), stream.tell(), os.pread(dup, 10, 0))
    print(stream.seek(2), os.read(fd, 2), stream.tell())
print(os.lseek(dup, 0, os.SEEK_SET), os.read(dup, 10), os.close(dup))
