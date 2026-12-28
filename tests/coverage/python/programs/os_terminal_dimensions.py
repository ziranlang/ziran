# Covers: stdlib.os.get_terminal_size
import os
import posix
import termios

master, slave = os.openpty()
try:
    for rows, columns in [(24, 80), (41, 101), (0, 0)]:
        termios.tcsetwinsize(slave, (rows, columns))
        current = os.get_terminal_size(master)
        print(type(current) is os.terminal_size, current.columns, current.lines, tuple(current))
        print(posix.get_terminal_size(slave) == current)
finally:
    os.close(master)
    os.close(slave)
r, w = os.pipe()
try:
    for descriptor in (r, -1, None, 2**31):
        try:
            os.get_terminal_size(descriptor)
        except (TypeError, OverflowError, OSError) as exc:
            print(type(exc).__name__, str(exc))
finally:
    os.close(r)
    os.close(w)
