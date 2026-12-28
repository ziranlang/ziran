# Covers: stdlib.os.getpid stdlib.os.getppid stdlib.os.getpgid stdlib.os.getpgrp stdlib.os.getsid
import os
import posix


class Current:
    def __index__(self):
        return 0


pid = os.getpid()
parent = os.getppid()
print(type(pid) is int, pid > 0, pid == posix.getpid())
print(type(parent) is int, parent >= 0, parent != pid, parent == posix.getppid())
print(os.getpgrp() == os.getpgid(pid=pid) == posix.getpgid(Current()) > 0)
print(os.getsid(Current()) == posix.getsid(pid) > 0)
for query in (os.getpgid, os.getsid):
    for invalid in (-1, 2**31 - 1, 2**31, -2**31 - 1, None, '1', 1.25):
        try:
            print(query(invalid))
        except OSError as error:
            print(type(error).__name__, error.errno)
        except (TypeError, OverflowError) as error:
            print(type(error).__name__)
for invalid in (lambda: os.getpid(1), lambda: os.getpgid(), lambda: os.getsid(pid=0)):
    try:
        invalid()
    except TypeError as error:
        print(type(error).__name__)
