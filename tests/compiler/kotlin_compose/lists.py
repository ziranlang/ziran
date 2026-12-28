"""Check Compose lazy lists in a Ziran window on a private display.

Each row's color names it, so one pixel column shows exactly which rows are drawn and where.
Run: python3 -B tests/compiler/kotlin_compose/lists.py [--shot FILE]
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
WIDTH, VIEW, BAR = 200, 400, 40
GAP, EDGE = 10, 10
ROWS = [50] + [30 + n % 3 * 20 for n in range(1, 61)]
STARTS = [sum(ROWS[:i]) + i * GAP for i in range(len(ROWS))]
LIMIT = STARTS[-1] + ROWS[-1] + 2 * EDGE - VIEW


def color(row, page):
    return (255, 255, 255) if row == 0 else (255 * page, row * 4, 0)


def column(top, page):
    """The expected colors down the middle of the list, scrolled by top pixels."""
    pixels = [(32, 32, 32)] * VIEW
    for row, (start, height) in enumerate(zip(STARTS, ROWS)):
        for y in range(max(0, start + EDGE - top), min(VIEW, start + EDGE - top + height)):
            pixels[y] = color(row, page)
    return pixels + [(0, 0, 255)] * BAR


class Window:
    def __init__(self, directory):
        self.directory = Path(directory)
        hidden = 'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'
        self.env = {key: value for key, value in os.environ.items() if key not in hidden}
        self.env.update(ZIRAN_ROOT=str(ROOT), HARMONY_DESKTOP_RECOVERY='0')
        image = self.directory / 'lists.zx'
        built = subprocess.run([ROOT / 'build/ziran-compile', 'build', HERE / 'lists.tsx', '-o', image],
                               env=self.env, capture_output=True, text=True, timeout=90)
        assert built.returncode == 0, built.stdout + built.stderr
        self.env['DISPLAY'] = display = f':{90 + os.getpid() % 900}'
        self.log = self.directory / 'log'
        self.window = None
        self.server = subprocess.Popen(['Xvfb', display, '-screen', '0', '640x640x24', '-nolisten', 'tcp'],
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        try:
            end = time.monotonic() + 5
            while not Path(f'/tmp/.X11-unix/X{display[1:]}').exists() and time.monotonic() < end:
                time.sleep(.05)
            with self.log.open('w') as output:
                self.window = subprocess.Popen([os.environ.get('ZIRAN_RUN', ROOT / 'build/ziran-ui'), image],
                                               env=self.env, stdout=output, stderr=subprocess.STDOUT)
            end, self.id = time.monotonic() + 10, ''
            while not self.id:
                self.alive()
                assert time.monotonic() < end, f'no window\n{self.log.read_text()}'
                found = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', 'Compose lists'],
                                       env=self.env, capture_output=True, text=True).stdout.split()
                self.id = found[-1] if found else ''
                time.sleep(.05)
            self.xdotool('windowfocus', self.id, 'mousemove', '--window', self.id, '100', '200')
        except BaseException:
            self.close()
            raise

    def alive(self):
        assert self.window.poll() is None, f'window exited {self.window.poll()}\n{self.log.read_text()}'

    def xdotool(self, *command):
        subprocess.run(['xdotool', *command], env=self.env, check=True, timeout=10)

    def pixels(self):
        raw = subprocess.run(['import', '-window', self.id, '-crop', f'1x{VIEW + BAR}+100+0', '-depth', '8',
                              'rgb:-'], env=self.env, capture_output=True, check=True).stdout
        return [tuple(raw[i:i + 3]) for i in range(0, len(raw), 3)]

    def position(self, page, expected=None):
        """Wait until the list rests at a layout Compose could show, and return its offset."""
        end, tops = time.monotonic() + 4, range(LIMIT + 1) if expected is None else [expected]
        last = None
        while time.monotonic() < end:
            self.alive()
            seen = self.pixels()
            top = next((top for top in tops if column(top, page) == seen), None)
            if top is not None and top == last:
                return top
            last = top
            time.sleep(.15)
        runs = [(y, seen[y]) for y in range(len(seen)) if not y or seen[y] != seen[y - 1]]
        raise AssertionError((page, expected, runs, self.log.read_text()))

    def settled(self):
        """The pixels once they stopped changing, whatever they show."""
        last, same = None, 0
        while same < 4:
            time.sleep(.15)
            seen = self.pixels()
            same = same + 1 if seen == last else 0
            last = seen
        return last

    def close(self):
        for process in (self.window, self.server):
            if process:
                process.terminate()
                process.wait(10)


def main(shot):
    with tempfile.TemporaryDirectory(prefix='lists-') as directory:
        window = Window(directory)
        try:
            window.position(0, 0)
            window.xdotool('key', 'a')
            window.position(0, STARTS[30])
            if shot:
                subprocess.run(['import', '-window', window.id, shot], env=window.env, check=True)
            # Rows above a jump were never measured. Scrolling back must not skip any.
            top = STARTS[30]
            for _ in range(8):
                window.xdotool('click', '4')
                moved = window.position(0)
                assert 0 < top - moved < VIEW / 2, (top, moved)
                top = moved
            window.xdotool('key', 'd')
            window.position(1, 0)
            window.xdotool('click', '--repeat', '3', '5')
            other = window.position(1)
            assert other > 0
            window.xdotool('key', 'e')
            window.position(0, top)
            window.xdotool('key', 'd')
            window.position(1, other)
            window.xdotool('key', 'f')
            window.xdotool('key', 'b')
            window.position(1, LIMIT)
            window.xdotool('key', 'c')
            window.position(1, 0)
            first = [max(i for i, start in enumerate(STARTS) if start <= at) for at in (top, other)]
            assert f'{first[0]} {first[1]} 0' in window.log.read_text().split('\n'), (first, window.log.read_text())
            # Tall cards are far from their first estimate when the tab comes back.
            window.xdotool('key', 'g')
            window.settled()
            for _ in range(9):
                window.xdotool('click', '--repeat', '3', '5')
                left = window.settled()
                window.xdotool('key', 'e')
                window.settled()
                window.xdotool('key', 'g')
                back = window.settled()
                assert left == back, [[(y, p[y]) for y in range(len(p)) if not y or p[y] != p[y - 1]]
                                      for p in (left, back)]
        finally:
            window.close()
    print('PASS lazy list rows, jumps, wheel scrolling and saved tab positions')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--shot', type=Path)
    main(parser.parse_args().shot)
