# Covers: stdlib.fcntl
import fcntl
import os

with open('state', 'w+b') as stream:
    fd = stream.fileno()
    print(fcntl.fcntl(stream, fcntl.F_GETFD) & fcntl.FD_CLOEXEC)
    print(fcntl.fcntl(fd, fcntl.F_SETFD, 0), os.get_inheritable(fd))
    for command in (fcntl.F_DUPFD, fcntl.F_DUPFD_CLOEXEC):
        alias = fcntl.fcntl(stream, command, 10)
        print(alias >= 10, os.get_inheritable(alias))
        flags = fcntl.fcntl(alias, fcntl.F_GETFL)
        print(flags & os.O_ACCMODE)
        print(fcntl.fcntl(alias, fcntl.F_SETFL, flags | os.O_NONBLOCK))
        print(os.get_blocking(alias), os.get_blocking(fd))
        os.set_blocking(fd, True)
        print(fcntl.fcntl(alias, fcntl.F_GETFL) & os.O_NONBLOCK)
        os.close(alias)
    other = os.open('state', os.O_RDWR)
    print(fcntl.flock(stream, fcntl.LOCK_EX))
    try:
        fcntl.flock(other, fcntl.LOCK_SH | fcntl.LOCK_NB)
    except BlockingIOError as error:
        print(error.errno)
    print(fcntl.flock(stream, fcntl.LOCK_UN), fcntl.flock(other, fcntl.LOCK_SH))
    os.close(other)
os.unlink('state')
