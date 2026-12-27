# Covers: stdlib.os.readv stdlib.os.writev stdlib.os.preadv stdlib.os.pwritev stdlib.os.open stdlib.os.close stdlib.os.lseek stdlib.os.pread
import os

fd = os.open('parts', os.O_CREAT | os.O_RDWR)
print(os.writev(fd, [b'12', b'', memoryview(b'345'), bytearray(b'67')]))
print(os.pwritev(fd, (b'a', b'bc'), 1), os.lseek(fd, 0, os.SEEK_CUR))
x, y = bytearray(b'---'), bytearray(b'-------')
print(os.preadv(fd, [x, memoryview(y)[1:]], 2), bytes(x), bytes(y))
print(os.lseek(fd, 0, os.SEEK_SET), os.readv(fd, [y, x]), bytes(y), bytes(x))
print(os.writev(fd, []), os.pread(fd, 20, 0), os.close(fd))
fd = os.open('parts', os.O_RDONLY)
for part in (b'x', memoryview(b'x')):
    try:
        os.readv(fd, [x, part])
    except BufferError as error:
        print(str(error), bytes(x), os.lseek(fd, 0, os.SEEK_CUR))
os.close(fd)
