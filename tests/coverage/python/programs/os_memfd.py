# Covers: stdlib.os.memfd_create stdlib.os.MFD_ALLOW_SEALING stdlib.os.MFD_CLOEXEC stdlib.fcntl
import fcntl
import os

for name in ('memory λ', b'filename', ''):
    fd = os.memfd_create(name=name)
    print(os.get_inheritable(fd), fcntl.fcntl(fd, fcntl.F_GET_SEALS))
    print(os.fstat(fd).st_nlink, os.write(fd, b'content'), os.pread(fd, 7, 0))
    os.close(fd)

for flags in (os.MFD_ALLOW_SEALING, os.MFD_CLOEXEC | os.MFD_ALLOW_SEALING):
    fd = os.memfd_create('seals', flags=flags)
    alias = os.dup(fd)
    print(os.get_inheritable(fd), fcntl.fcntl(alias, fcntl.F_GET_SEALS))
    os.write(alias, b'abc')
    for seal in (fcntl.F_SEAL_GROW, fcntl.F_SEAL_SHRINK, fcntl.F_SEAL_WRITE, fcntl.F_SEAL_SEAL):
        print(fcntl.fcntl(fd, fcntl.F_ADD_SEALS, seal), fcntl.fcntl(alias, fcntl.F_GET_SEALS))
    for operation in (lambda: os.ftruncate(alias, 4), lambda: os.ftruncate(fd, 1),
                      lambda: os.pwrite(alias, b'X', 0),
                      lambda: fcntl.fcntl(alias, fcntl.F_ADD_SEALS, fcntl.F_SEAL_WRITE)):
        try:
            operation()
        except OSError as error:
            print(type(error).__name__, error.errno)
    os.close(fd)
    print(os.pread(alias, 3, 0))
    os.close(alias)

for value in ('a' * 250, 'ab\x00c', b'\x00'):
    try:
        os.memfd_create(value)
    except (ValueError, OSError) as error:
        print(type(error).__name__, str(error))
