# Covers: stdlib.posix
import posix
import os

fd = posix.open(b'bytes-\xff', posix.O_WRONLY | posix.O_CREAT | posix.O_EXCL, 0o600)
print(os.write(fd, b'first'), posix.write(fd, b'second'), posix.fstat(fd).st_size)
print(posix.get_inheritable(fd), posix.get_blocking(fd))
posix.close(fd)
print(posix.listdir(b'.'), posix.stat(b'bytes-\xff').st_mode & 0o777)
posix.rename(b'bytes-\xff', b'next')
with open('next', 'rb') as input_file:
    print(posix.read(input_file.fileno(), 5), input_file.read())
posix.unlink('next')
r, w = posix.pipe()
print(posix.write(w, b'abc'), os.read(r, 3))
os.close(r)
os.close(w)
try:
    posix.stat('next')
except posix.error as error:
    print(type(error).__name__, error.errno, error.filename)
