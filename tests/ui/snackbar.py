"""Drive the shared toast in its production Linux window on a private display.

Run: python3 tests/ui/snackbar.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get('BUILD_DIR', ROOT / 'build')).resolve()
RUNNER = Path(os.environ.get('ZIRAN_RUN', BUILD / 'ziran-run'))


class Window:
    def __init__(self, image, display, directory, size, title='Toast check'):
        env = {key: value for key, value in os.environ.items()
               if key not in ('WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        env.update(DISPLAY=display, HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
        self.env, self.log = env, Path(directory) / 'log'
        self.output = self.log.open('w')
        self.process = subprocess.Popen(['stdbuf', '-oL', RUNNER, image], env=env,
                                        stdout=self.output, stderr=subprocess.STDOUT)
        self.id = self.until(lambda: self.tool('search', '--onlyvisible', '--name',
                                               title).split())[-1]
        self.tool('windowsize', self.id, *map(str, size))
        self.tool('windowmove', self.id, '0', '0')
        self.until(lambda: self.state().get('view') == size and len(self.state()) > 1)

    def tool(self, *arguments):
        return subprocess.run(['xdotool', *arguments], env=self.env, capture_output=True,
                              text=True).stdout

    def state(self):
        lines = [line for line in self.log.read_text().splitlines() if line.startswith('view=')]
        if not lines:
            return {}
        view, *rest = lines[-1].split()
        values = {'view': tuple(map(int, view[5:].split('x')))}
        for item in rest:
            name, value = item.split('=')
            numbers = tuple(map(float, value.split(',')))
            values[name] = numbers if len(numbers) > 1 else int(numbers[0])
        return values

    def until(self, ready, seconds=10):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            assert self.process.poll() is None, self.log.read_text()
            value = ready()
            if value:
                return value
            time.sleep(0.05)
        raise AssertionError(self.log.read_text())

    def click(self, name):
        x, y, width, height = self.state()[name]
        self.tool('mousemove', '--window', self.id, str(int(x + width / 2)),
                  str(int(y + height / 2)), 'click', '1')

    def shot(self, directory, name):
        if directory:
            time.sleep(0.3)
            subprocess.run(['import', '-window', self.id, str(Path(directory) / name)],
                           env=self.env, check=True)

    def contrast(self, name):
        """Hover a button and compare its lightest and darkest pixels."""
        x, y, width, height = self.state()[name]
        self.tool('mousemove', '--window', self.id, str(int(x + 3)), str(int(y + height / 2)))
        time.sleep(0.4)
        return self.levels(x + 4, y + 4, width - 8, height - 8)

    def levels(self, x, y, width, height):
        """Return the contrast between an area's lightest and darkest pixels."""
        area = f'{int(width)}x{int(height)}+{int(x)}+{int(y)}'
        levels = subprocess.run(['import', '-window', self.id, '-crop', area, '-colorspace',
                                 'Gray', '-format', '%[fx:minima] %[fx:maxima]', 'info:-'],
                                env=self.env, capture_output=True, text=True, check=True).stdout
        low, high = map(float, levels.split()[-2:])
        return (max(low, high) + 0.05) / (min(low, high) + 0.05), levels

    def close(self):
        self.process.terminate()
        self.process.wait(10)
        self.output.close()


def overlap(a, b):
    return a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def check(image, display, size, shots):
    phone = size[0] < 600
    margin = 8 if phone else 16
    # A phone keeps its 72 px top bar free above the first toast.
    top = 72 + margin if phone else margin
    with tempfile.TemporaryDirectory(prefix='toast-window-') as directory:
        window = Window(image, display, directory, size)
        try:
            window.click('save')
            box = window.until(lambda: window.state().get('saved'))
            opened = time.monotonic()
            assert box[0] + box[2] == size[0] - margin and box[1] == top, box
            assert box[3] == 56, ('one line of text keeps its size', box)
            close = window.state()['saved-close']
            assert close[2] >= 48 and close[3] >= 48, close
            window.click('fail')
            stacked = window.until(lambda: 'failed' in window.state() and
                                   not overlap(window.state()['saved'],
                                               window.state()['failed']) and window.state())
            assert stacked['failed'][1] == box[1] + box[3] + 8, stacked
            window.shot(shots, f'stack-{size[0]}.png')
            # A tap on the page reaches the page and leaves both toasts alone.
            window.click('page')
            state = window.until(lambda: window.state()['taps'] == 1 and window.state())
            assert 'saved' in state and 'failed' in state, state
            window.until(lambda: 'saved' not in window.state())
            assert 2.5 < time.monotonic() - opened < 4.5, time.monotonic() - opened
            moved = window.until(lambda: window.state()['failed'][1] == top and window.state())
            assert moved['failed'][3] >= 48
            # The × closes a toast whose app keeps reporting the condition.
            window.click('failed-close')
            window.until(lambda: 'failed' not in window.state())
            time.sleep(0.5)
            assert 'failed' not in window.state()
            window.click('again')
            window.until(lambda: 'failed' in window.state())
            window.click('failed-close')
            window.until(lambda: 'failed' not in window.state())
            window.click('delete')
            window.until(lambda: 'undo-action' in window.state())
            for scheme in ('light', 'dark'):
                x, y, _, height = window.state()['undo']
                time.sleep(0.3)
                ratio, levels = window.levels(x + 16, y + 8, 90, height - 16)
                assert ratio > 4.5, (scheme, 'message', levels)
                for name in ('undo-action', 'undo-close'):
                    ratio, levels = window.contrast(name)
                    assert ratio > 2.5, (scheme, name, levels)
                window.shot(shots, f'hover-{scheme}-{size[0]}.png')
                window.click('dark')
            window.click('undo-action')
            window.until(lambda: window.state()['taps'] == 101 and 'undo' not in window.state())
            # A toast opened from a dialog sits above it and can be dismissed.
            window.click('open')
            window.until(lambda: 'ok' in window.state())
            window.click('reset')
            window.until(lambda: 'failed' in window.state())
            window.shot(shots, f'dialog-{size[0]}.png')
            window.click('failed-close')
            window.until(lambda: 'failed' not in window.state())
            assert 'ok' in window.state(), 'the dialog must stay open'
        finally:
            window.close()


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', help='Keep screenshots in this directory')
    options = parser.parse_args()
    display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '1024x900x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        with tempfile.TemporaryDirectory(prefix='toast-') as temporary:
            image = Path(temporary) / 'snackbar.zx'
            subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / 'tests/ui/snackbar.tsx',
                            '-o', image], cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)},
                           check=True)
            for size in ((800, 600), (360, 640)):
                check(image, display, size, options.shots)
                print(f'{size[0]}x{size[1]}: position, stacking, auto-hide, close, action and '
                      'dialog layering passed')
    finally:
        server.terminate()
        server.wait(10)
