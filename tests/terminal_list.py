#!/usr/bin/env python3
"""Uses examples/terminal-list in a terminal of its own, and checks that it restores it."""
import fcntl
import os
from pathlib import Path
import pty
import select
import signal
import struct
import subprocess
import tempfile
import termios
import time

SDK = Path(__file__).resolve().parents[1]
LEAVE = b'\x1b[?1049l'


def count(items):
    """Only the digit of `1 to do` is sent when it changes."""
    return b'\x1b[1;4H\x1b[0;1;36m%d' % items


class Terminal:
    def __init__(self, image):
        self.master, self.port = pty.openpty()
        self.resize(60, 10)
        self.before = termios.tcgetattr(self.port)
        self.seen = b''
        self.program = subprocess.Popen([SDK / 'ziran', 'run', image], stdin=self.port, stdout=self.port,
                                        stderr=subprocess.STDOUT)

    def resize(self, columns, rows):
        fcntl.ioctl(self.port, termios.TIOCSWINSZ, struct.pack('4H', rows, columns, 0, 0))

    def wait(self, text):
        end = time.monotonic() + 30
        while text not in self.seen:
            assert time.monotonic() < end, f'{text} did not come: {self.seen[-500:]}'
            if select.select([self.master], [], [], .1)[0]:
                self.seen += os.read(self.master, 65536)

    def send(self, text, answer):
        self.seen = b''
        os.write(self.master, text)
        self.wait(answer)

    def close(self, code):
        self.wait(LEAVE)
        assert self.program.wait(30) == code, self.program.returncode
        assert termios.tcgetattr(self.port) == self.before, 'the terminal was not restored'
        os.close(self.master)
        os.close(self.port)


with tempfile.TemporaryDirectory() as folder:
    image = f'{folder}/list.zx'
    subprocess.run([SDK / 'ziran', 'build', SDK / 'examples/terminal-list/main.ts', '-o', image], check=True)

    terminal = Terminal(image)
    terminal.wait(b'2 to do')
    assert '写一封信'.encode() in terminal.seen
    terminal.send(b'\r', count(1))
    terminal.send(b'\x1b[B\x1b', b'\x1b[?2026l')  # Down, and the start of something more.
    terminal.send(b'[3~', count(0))
    terminal.send('\xfc'.encode(), '\xfc'.encode())
    os.write(terminal.master, '中'.encode()[:2])  # A character whose end comes later.
    time.sleep(.3)
    terminal.send('中'.encode()[2:], '中'.encode())
    terminal.send(b'\x1b[200~ a\nb\x1b[201~', b'a\x1b[1Cb')
    terminal.send(b'\r', count(1))
    terminal.send(b'\x1b[<0;4;2M\r', count(2))
    terminal.seen = b''
    terminal.resize(50, 9)
    os.kill(terminal.program.pid, signal.SIGWINCH)  # Its own controlling terminal would do it.
    terminal.wait(b'\x1b[2J')
    terminal.send(b'\x1b', '[ ] \xfc中 a b'.encode())
    assert b'[ ] Water the plants' in terminal.seen and b'kitchen' not in terminal.seen
    terminal.close(0)

    terminal = Terminal(image)
    terminal.wait(b'2 to do')
    terminal.program.terminate()
    terminal.close(-signal.SIGTERM)

    shown = subprocess.run([SDK / 'ziran', 'run', image], stdin=subprocess.DEVNULL, capture_output=True, check=True)
    assert shown.stdout == b'This example needs a terminal.\n', shown
print('terminal list: every case passed')
