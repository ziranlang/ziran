"""Properties that apps set often do what they do in React Native.

Uses the page that runs in stock React Native on a phone, too:
tests/android/properties.tsx. Reads what the page tells after each step.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
PAGE = ROOT / 'tests/android/properties.tsx'


def tool(*words):
    subprocess.run(['xdotool', *map(str, words)], check=True)


class Page:
    def __init__(self, directory):
        image = Path(directory) / 'properties.zx'
        subprocess.run([ROOT / 'build/ziran-compile', 'build', PAGE, '-o', image], cwd=ROOT,
                       check=True, stdout=subprocess.DEVNULL)
        self.log = Path(directory) / 'log'
        self.read = 0
        # Only stdout carries page events. Keep host diagnostics on stderr.
        with self.log.open('w') as out:
            self.app = subprocess.Popen([ROOT / 'build/ziran-compile', 'run', image], cwd=ROOT,
                                        stdout=out)

    def told(self, *wanted):
        """What the page told since the last call; it must be WANTED, in this order."""
        for _ in range(300):
            lines = self.log.read_text().splitlines()[self.read:]
            if len(lines) >= len(wanted):
                break
            assert self.app.poll() is None, self.log.read_text()
            time.sleep(0.1)
        time.sleep(0.3)
        lines = self.log.read_text().splitlines()[self.read:]
        self.read += len(lines)
        assert lines == list(wanted), f'told {lines}, not {list(wanted)}'

    def rest(self):
        """What the page told until it moved no longer."""
        time.sleep(1.5)
        lines = self.log.read_text().splitlines()[self.read:]
        self.read += len(lines)
        return lines

    def tap(self, x, y, *wanted):
        tool('mousemove', x, y, 'mousedown', 1)
        time.sleep(0.05)
        tool('mouseup', 1)
        self.told(*wanted)

    def key(self, name, *wanted):
        tool('key', name)
        self.told(*wanted)

    def onward(self, *wanted):
        self.tap(170, 80, *wanted)


def touch(names, x, y):
    """A contact goes in from the outermost view and out again."""
    lines = []
    for phase, inwards, now in ('start', 'Start', 1), ('end', 'End', 0):
        lines += [f'{name}:{inwards}{now}/1@{x},{y}' for name in names]
        lines += [f'{name}:{phase}{now}/1@{x},{y}' for name in reversed(names)]
    return lines


def inside(page):
    page.told(*page_sizes(page))
    page.onward()  # fields
    page.onward()  # lines
    page.onward()  # touches
    both = touch('ab', 100, 130)
    page.tap(100, 130, *both[:4], 'press', *both[4:])
    page.tap(100, 180, *touch('at', 100, 180))
    page.tap(100, 300, *touch('asc', 100, 300))
    page.onward()  # slop
    for x, y, *name in ((80, 135, 'one'), (52, 180, 'one'), (80, 203, 'one'), (105, 180),
                        (80, 250, 'two'), (80, 315, 'two'), (130, 280), (80, 330, 'three'),
                        (70, 392), (110, 420, 'four'), (130, 420)):
        page.tap(x, y, *name)
    page.onward()  # focus
    page.tap(100, 120, 'press', 'b+', 'a+')
    page.tap(100, 205, 'f+', 'b-', 'a-', 'a+')
    page.tap(100, 250, 'f-', 'a-', 'g+', 'a+')
    page.key('Tab', 'g-', 'a-')
    page.key('Tab', 'b+', 'a+')
    page.key('Tab', 'b-', 'a-', 'v+', 'a+')
    page.onward('1:130', 'size411x1000')
    page.tap(100, 120)  # within scrollEventThrottle
    time.sleep(0.7)
    page.tap(100, 120, '2:530')
    page.tap(100, 160, 'size411x1250')
    page.onward()  # kept
    # The first row in sight stays, unless the list is near its top and glides there.
    tool('mousemove', 100, 120, 'click', 1)
    lines = page.rest()
    assert sorted(lines[:2]) == ['cards150', 'rows150'] and lines[-1] == 'rows0', lines
    tool('mousemove', 100, 480, 'click', 5)
    place = int(page.rest()[-1].removeprefix('cards'))
    assert place > 150, place
    tool('mousemove', 100, 120, 'click', 1)
    lines = page.rest()
    assert f'cards{place + 150}' in lines and lines[-1] == 'rows0', lines
    print('PASS touches, slop, focus, offsets and held rows as in React Native')


def page_sizes(page):
    for _ in range(600):
        lines = page.log.read_text().splitlines()
        if len(lines) >= 7:
            break
        assert page.app.poll() is None, lines
        time.sleep(0.1)
    names = ['plain', 'sized', 'fixed', 'most', 'lines', 'field', 'fixedfield']
    assert all(line.startswith(name) for line, name in zip(lines, names, strict=True)), lines
    return lines


if '--inside' in sys.argv:
    with tempfile.TemporaryDirectory(prefix='react-properties-') as folder:
        page = Page(folder)
        try:
            inside(page)
        finally:
            page.app.kill()
            page.app.wait()
else:
    environment = {key: value for key, value in os.environ.items()
                   if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                                  'DBUS_SESSION_BUS_ADDRESS')}
    environment.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 411x800x24',
                    sys.executable, __file__, '--inside'], env=environment, check=True,
                   timeout=300)
