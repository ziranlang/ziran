# Covers: stdlib.os.lockf stdlib.os.F_LOCK stdlib.os.F_TEST stdlib.os.F_TLOCK stdlib.os.F_ULOCK
import os

fd = os.open('lock', os.O_CREAT | os.O_RDWR, 0o600)
other = os.open('lock', os.O_RDONLY)
print(os.lockf(fd, os.F_TLOCK, 10), os.lockf(other, os.F_TEST, 10))
os.lseek(fd, 3, 0)
print(os.lockf(fd, os.F_ULOCK, 4), os.lockf(fd, os.F_LOCK, -2))
print(os.lockf(fd, os.F_LOCK, 0), os.lseek(fd, 0, 1))
for desc, command, length in ((fd, -1, 0), (fd, os.F_LOCK, -4), (other, os.F_TLOCK, 1)):
    try:
        print(os.lockf(desc, command, length))
    except OSError as exc:
        print(type(exc).__name__, exc.errno)
os.close(other)
os.close(fd)
