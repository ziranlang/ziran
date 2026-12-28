# Covers: stdlib.termios
import os
import termios as t


def attempt(callable, *args):
    try:
        print(callable(*args))
    except Exception as exc:
        print(isinstance(exc, t.error), type(exc).__name__, exc.args)


r, w = os.pipe()
try:
    attempt(t.tcgetattr, r)
    attempt(t.tcgetwinsize, w)
    attempt(t.tcdrain, r)
finally:
    os.close(r)
    os.close(w)
attempt(t.tcgetattr, r)
attempt(t.tcgetattr, -1)
attempt(t.tcgetattr, None)
attempt(t.tcgetattr, 1.25)
master, slave = os.openpty()
try:
    attempt(t.tcflush, slave, 100)
    attempt(t.tcflow, slave, 100)
    attempt(t.tcsetwinsize, slave, (2,))
    attempt(t.tcsetwinsize, slave, (-1, 42))
    attempt(t.tcsetwinsize, slave, [25, 65536])
    mode = t.tcgetattr(slave)
    attempt(t.tcsetattr, slave, 42, mode)
    attempt(t.tcsetattr, slave, t.TCSANOW, tuple(mode))
    attempt(t.tcsetattr, slave, t.TCSANOW, mode[:6] + [[]])
    mode[6][-1] = b'too long'
    attempt(t.tcsetattr, slave, t.TCSANOW, mode)
finally:
    os.close(master)
    os.close(slave)
