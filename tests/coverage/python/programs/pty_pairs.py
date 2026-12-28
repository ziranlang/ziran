# Covers: stdlib.os.openpty stdlib.os.posix_openpt stdlib.os.grantpt stdlib.os.unlockpt stdlib.os.ptsname stdlib.os.ttyname stdlib.os.tcgetpgrp stdlib.pty
import os
import pty


class Handle:
    def __init__(self, fd):
        self.fd = fd

    def fileno(self):
        return self.fd


def inspect_pair(master, slave):
    print(os.isatty(master), os.isatty(slave), os.tcgetpgrp(master))
    print(os.get_inheritable(master), os.get_inheritable(slave))
    print(os.ttyname(master), os.ptsname(Handle(master)) == os.ttyname(slave))
    print(os.write(slave, b'terminal\n'), os.read(master, 32))
    for operation in (os.ptsname, os.grantpt, os.unlockpt, os.tcgetpgrp):
        try:
            operation(slave)
        except OSError as exc:
            print(exc.errno, exc.strerror)


for pair in (os.openpty, pty.openpty):
    master, slave = pair()
    try:
        inspect_pair(master, slave)
    finally:
        os.close(slave)
        os.close(master)

master = os.posix_openpt(os.O_RDWR | os.O_NOCTTY)
try:
    print(os.grantpt(Handle(master)), os.unlockpt(master))
    slave = os.open(os.ptsname(master), os.O_RDWR | os.O_NOCTTY)
    try:
        inspect_pair(master, slave)
    finally:
        os.close(slave)
finally:
    os.close(master)
for operation in (os.ptsname, os.grantpt, os.unlockpt, os.ttyname, os.tcgetpgrp):
    for descriptor in (master, -1):
        try:
            operation(descriptor)
        except (OSError, ValueError) as exc:
            print(type(exc).__name__, str(exc))
