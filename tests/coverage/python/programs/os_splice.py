# Covers: stdlib.os.splice stdlib.os.SPLICE_F_MOVE stdlib.os.SPLICE_F_NONBLOCK stdlib.os.SPLICE_F_MORE
import os

fd = os.open('file', os.O_CREAT | os.O_RDWR, 0o600)
os.write(fd, b'abcdefghij')
a, b = os.pipe()
c, d = os.pipe()
print(os.splice(fd, b, 6, offset_src=2, flags=os.SPLICE_F_MOVE | os.SPLICE_F_MORE))
print(os.lseek(fd, 0, os.SEEK_CUR), os.splice(src=a, dst=d, count=3), os.read(c, 3))
print(os.splice(a, fd, 3, None, 1), os.pread(fd, 10, 0), os.lseek(fd, 0, os.SEEK_CUR))
for args in ((a, d, 1, None, None, os.SPLICE_F_NONBLOCK), (fd, fd, 1), (a, fd, 2, 1),
             (fd, b, 2, 1, 1), (-1, -1, 0), (-1, -1, -1), (-1, -1, 1, None, None, -1)):
    try:
        print(os.splice(*args))
    except OSError as error:
        print(type(error).__name__, error.errno)
    except ValueError as error:
        print(str(error))
os.close(b)
print(os.splice(a, fd, 4))
for desc in (fd, a, c, d):
    os.close(desc)

# A pipe keeps a reference to the source pages during an overlapping write.
fd = os.open('file', os.O_RDWR | os.O_TRUNC)
os.write(fd, bytes(range(128)))
r, w = os.pipe()
print(os.splice(fd, w, 12, 6, None, os.SPLICE_F_MORE))
os.close(w)
print(os.splice(r, fd, 120, None, 15, os.SPLICE_F_MORE))
print(os.pread(fd, 12, 15), os.lseek(fd, 0, os.SEEK_CUR))
os.close(r)
os.close(fd)
