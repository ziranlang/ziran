# Covers: stdlib.termios stdlib.tty
import os
import termios as t
import tty

master, slave = os.openpty()
try:
    original = t.tcgetattr(slave)
    print(original, t.tcgetwinsize(master))
    print(t.tcsetwinsize(slave, (27, 101)), t.tcgetwinsize(master))
    print(t.tcsetwinsize(master, [40, 92]), t.tcgetwinsize(slave))
    print(tty.setraw(slave) == original)
    raw = t.tcgetattr(slave)
    print(raw)
    print(os.write(master, b'\x03\r\x00\xff'), os.read(slave, 4))
    print(t.tcflow(slave, t.TCOOFF), t.tcflow(slave, t.TCOON))
    print(t.tcdrain(slave), t.tcflush(slave, t.TCIOFLUSH), t.tcsendbreak(slave, 0))
    print(t.tcsetattr(slave, t.TCSANOW, original), t.tcgetattr(slave) == original)
    print(tty.setcbreak(slave, t.TCSADRAIN) == original)
    current = t.tcgetattr(master)
    print(current)
    current[4] = current[5] = t.B9600
    current[6][t.VINTR] = b'\x05'
    t.tcsetattr(slave, t.TCSANOW, current)
    print(t.tcgetattr(slave))
    t.tcsetattr(slave, t.TCSANOW, original)
    print(t.tcgetattr(slave) == original)
finally:
    os.close(slave)
    os.close(master)
