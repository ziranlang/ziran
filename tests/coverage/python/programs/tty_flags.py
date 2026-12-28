# Covers: stdlib.tty
import termios
import tty

for transform in (tty.cfmakeraw, tty.cfmakecbreak):
    controls = [b'x'] * termios.NCCS
    mode = [65535, 65535, 65535, 65535, termios.B9600, termios.B9600, controls]
    print(transform(mode), mode[:6])
    print(mode[6][termios.VMIN], mode[6][termios.VTIME], mode[6][termios.VINTR])
    print(mode[6] is controls, controls[termios.VMIN], controls[termios.VTIME])
