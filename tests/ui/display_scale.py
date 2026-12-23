"""Check windows on displays of 100, 125, 150 and 200 %, with Chromium as the reference.

The rules for the scale are tested first. Then tests/ui/display_scale.tsx opens on a private
display at each scale: every edge must be on Chromium's pixel, a click on each side of an edge
must reach the box drawn there, and a field must take text. Last, a stand-in for the desktop
changes the scale while the window is open, also to values that can't be meant.

Run: python3 tests/ui/display_scale.py [--shots DIRECTORY]. Set ZIRAN_RUN to use another runner.
"""
import argparse
import contextlib
import ctypes
import math
import os
from pathlib import Path
import re
import shlex
import struct
import subprocess
import tempfile
import time

from snackbar import BUILD, ROOT, RUNNER

SOURCE = ROOT / 'tests/ui/display_scale.tsx'
WIDTH, HEIGHT = 401, 301
SCALES = {96: 1, 120: 1.25, 144: 1.5, 192: 2}
CLEARED = ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS', 'GDK_SCALE',
           'GDK_DPI_SCALE')
env = {key: value for key, value in os.environ.items() if key not in CLEARED}
env.update(HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none', ZIRAN_ROOT=str(ROOT))


class Picture:
    def __init__(self, path):
        size = subprocess.run(['identify', '-format', '%w %h', path], check=True, text=True,
                              capture_output=True).stdout.split()
        self.width, self.height = map(int, size)
        self.data = subprocess.run(['convert', path, '-depth', '8', 'rgb:-'], check=True,
                                   capture_output=True).stdout

    def at(self, x, y):
        start = 3 * (y * self.width + x)
        return tuple(self.data[start:start + 3])


def rules(directory):
    program = f'{directory}/rules'
    flags = subprocess.run(['pkg-config', '--cflags', '--libs', 'x11', 'glib-2.0'], check=True,
                           text=True, capture_output=True).stdout
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', '-Isrc', 'tests/x11-scale.c', '-o', program,
                    *shlex.split(flags), '-lm'], cwd=ROOT, check=True)
    subprocess.run([program], env=env, check=True)


def chromium(directory):
    """The page's own markup, without what it does."""
    markup = re.search(r'<main.*</main>', SOURCE.read_text(), re.S)[0]
    markup = re.sub(r'on(Click|Input)=\{[^{}]*\}', '', markup)
    markup = markup.replace('value={text.value}', 'value="Typed"')
    markup = re.sub(r'<(div|rect)([^<>]*?)\s*/>', r'<\1\2></\1>', markup)
    page = Path(directory) / 'scale.html'
    page.write_text('<!doctype html><body style="margin:0">' + markup)
    pictures = {}
    for dpi, scale in SCALES.items():
        path = f'{directory}/chromium-{dpi}.png'
        subprocess.run(['chromium', '--headless', '--no-sandbox', '--hide-scrollbars',
                        f'--user-data-dir={directory}/profile', f'--screenshot={path}',
                        f'--force-device-scale-factor={scale}',
                        f'--window-size={WIDTH},{HEIGHT}', page.as_uri()],
                       env=env, check=True, capture_output=True, timeout=60)
        pictures[dpi] = Picture(path)
    return pictures


class Window:
    def __init__(self, image, directory, title='Display scale', **more):
        self.log = Path(directory) / 'log'
        self.env = env | more
        self.process = subprocess.Popen(['stdbuf', '-oL', RUNNER, image], env=self.env,
                                        stdout=self.log.open('w'), stderr=subprocess.STDOUT)
        self.id = self.until(lambda: self.tool('search', '--onlyvisible', '--name',
                                               title).split())[-1]
        self.tool('windowmove', self.id, '0', '0')
        time.sleep(0.4)

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.process.terminate()
        self.process.wait(timeout=10)

    def tool(self, *arguments):
        return subprocess.run(['xdotool', *map(str, arguments)], env=self.env, text=True,
                              capture_output=True).stdout

    def until(self, ready, seconds=5):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            assert self.process.poll() is None, self.log.read_text()[-2000:]
            value = ready()
            if value:
                return value
            time.sleep(0.03)
        raise AssertionError(self.log.read_text()[-2000:])

    def size(self):
        text = self.tool('getwindowgeometry', self.id)
        return tuple(map(int, re.search(r'Geometry: (\d+)x(\d+)', text).groups()))

    def lines(self, word):
        return re.findall(rf'^{word} (.*)$', self.log.read_text(), re.M)

    def shot(self, path):
        """The window once the page is drawn, which takes a moment after it opens."""
        def drawn():
            subprocess.run(['import', '-window', self.id, path], env=self.env, check=True)
            picture = Picture(path)
            return (picture.width, picture.height) == self.size() and \
                picture.at(picture.width - 1, picture.height - 1) == (0xf0,) * 3 and picture
        return self.until(drawn, 20)


def compare(picture, wanted, scale):
    """Edges, thin lines and pictures on the same pixel. Text and the round corners are smoothed
    differently, and Chromium dithers the gradient."""
    skipped = [(0, 58, 401, 145), (12, 153, 191, 183), (222, 12, 307, 55)]
    skipped = [[edge * scale for edge in box] for box in skipped]
    square = [edge * scale for edge in (203, 97, 244, 138)]
    different = []
    for y in range(min(picture.height, wanted.height)):
        for x in range(min(picture.width, wanted.width)):
            place = (x + .5, y + .5)
            within = [a <= place[0] < c and b <= place[1] < d for a, b, c, d in skipped]
            inside = square[0] - 2 <= x <= square[2] + 2 and square[1] - 2 <= y <= square[3] + 2
            if any(within) and not inside:
                continue
            if max(abs(a - b) for a, b in zip(picture.at(x, y), wanted.at(x, y))) > 3:
                different.append((x, y))
    assert not different, (scale, len(different), different[:8])


NAMES = {(0xc0, 0x1c, 0x28): 'a', (0x26, 0xa2, 0x69): 'b', (0x1a, 0x5f, 0xb4): 'c'}


def click_edges(window, picture, scale):
    """The box that is drawn at a pixel is the one a click there reaches."""
    row, count = int(20 * scale), len(window.lines('click'))
    colors = [NAMES.get(picture.at(x, row)) for x in range(int(116 * scale))]
    edges = [x for x in range(1, len(colors)) if colors[x] != colors[x - 1]]
    assert len(edges) == 6, (scale, edges)
    for x in sorted({place for edge in edges for place in (edge - 1, edge)}):
        window.tool('mousemove', '--window', window.id, x, row, 'click', '1')
        if colors[x]:
            count += 1
            window.until(lambda: len(window.lines('click')) == count)
            expected = [str(count), colors[x], *(str(math.ceil((place + .5) / scale) - 1) for place in (x, row))]
            assert window.lines('click')[-1].split() == expected, (scale, x, expected)
    time.sleep(0.2)
    assert len(window.lines('click')) == count, 'a click between the boxes'


class Desktop:
    """Publishes the settings that a desktop would, as the XSETTINGS specification describes."""

    def __init__(self, display):
        x = self.x = ctypes.CDLL('libX11.so.6')
        number, pointer = ctypes.c_ulong, ctypes.c_void_p
        x.XOpenDisplay.restype = pointer
        x.XInternAtom.restype = x.XDefaultRootWindow.restype = number
        x.XCreateSimpleWindow.restype = number
        x.XInternAtom.argtypes = [pointer, ctypes.c_char_p, ctypes.c_int]
        x.XDefaultRootWindow.argtypes = x.XFlush.argtypes = x.XCloseDisplay.argtypes = [pointer]
        x.XCreateSimpleWindow.argtypes = [pointer, number, *[ctypes.c_int] * 2,
                                          *[ctypes.c_uint] * 3, number, number]
        x.XSetSelectionOwner.argtypes = [pointer, number, number, number]
        x.XChangeProperty.argtypes = [pointer, number, number, number, ctypes.c_int,
                                      ctypes.c_int, ctypes.c_char_p, ctypes.c_int]
        x.XSendEvent.argtypes = [pointer, number, ctypes.c_int, ctypes.c_long, pointer]
        self.display = x.XOpenDisplay(display.encode())
        self.root = x.XDefaultRootWindow(self.display)
        self.owner = x.XCreateSimpleWindow(self.display, self.root, 0, 0, 1, 1, 0, 0, 0)
        self.selection, self.settings, self.manager = (
            x.XInternAtom(self.display, name, 0)
            for name in (b'_XSETTINGS_S0', b'_XSETTINGS_SETTINGS', b'MANAGER'))
        self.serial, self.announced = 0, False

    def publish(self, **values):
        names = {'dpi': b'Xft/DPI', 'window': b'Gdk/WindowScalingFactor'}
        self.serial += 1
        data = struct.pack('<BxxxII', 0, self.serial, len(values))
        for key, value in values.items():
            name = names[key]
            data += struct.pack('<BxH', 0, len(name)) + name.ljust((len(name) + 3) & ~3, b'\0')
            data += struct.pack('<Ii', self.serial, value * 1024 if key == 'dpi' else value)
        self.x.XChangeProperty(self.display, self.owner, self.settings, self.settings, 8, 0,
                               data, len(data))
        if not self.announced:
            self.announced = True
            self.x.XSetSelectionOwner(self.display, self.selection, self.owner, 0)
            event = ctypes.create_string_buffer(192)
            struct.pack_into('@iLiPLLi5l', event, 0, 33, 0, 0, 0, self.root, self.manager, 32,
                             0, self.selection, self.owner, 0, 0)
            self.x.XSendEvent(self.display, self.root, 0, 1 << 17, event)
        self.x.XFlush(self.display)

    def close(self):
        self.x.XCloseDisplay(self.display)


def change_while_running(window, wanted, directory, shots):
    def expect(result, **values):
        desktop.publish(**values)
        size = tuple(int(units * result / 96) for units in (WIDTH, HEIGHT))
        window.until(lambda: window.size() == size)
        time.sleep(0.4)
        assert window.size() == size, 'the size stays'
        if result in wanted:
            picture = window.shot(f'{shots or directory}/changed-{result}.png')
            compare(picture, wanted[result], SCALES[result])
            click_edges(window, picture, SCALES[result])

    desktop = Desktop(env['DISPLAY'])
    expect(144, dpi=144)
    expect(192, dpi=96, window=2)
    expect(192, dpi=192, window=2)
    for nonsense in ({'dpi': 0}, {'dpi': -96}, {'dpi': 50}, {'dpi': 9999}, {'window': 0},
                     {'window': -2}, {'window': 50}):
        expect(96, **nonsense)
        expect(120, dpi=120)
    desktop.close()
    time.sleep(0.4)
    assert window.size() == (501, 376), 'a desktop that ends leaves the scale'
    desktop = Desktop(env['DISPLAY'])
    expect(96, dpi=96, window=1)
    desktop.close()


def resource(dpi):
    subprocess.run(['xrdb', '-load'], input=f'Xft.dpi: {dpi}\n', env=env, text=True, check=True)


@contextlib.contextmanager
def private_display():
    reader, writer = os.pipe()
    # A display without -noreset forgets its resources when the last program leaves.
    display = subprocess.Popen(['Xvfb', '-displayfd', str(writer), '-screen', '0', '1000x800x24',
                                '-nolisten', 'tcp', '-noreset'],
                               pass_fds=[writer], env=env, stderr=subprocess.DEVNULL)
    os.close(writer)
    try:
        with os.fdopen(reader) as pipe:
            env['DISPLAY'] = ':' + pipe.readline().strip()
        yield
    finally:
        display.terminate()
        display.wait(timeout=10)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', type=Path)
    shots = parser.parse_args().shots
    if shots:
        shots.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='display-scale-') as directory:
        rules(directory)
        image = f'{directory}/scale.zx'
        subprocess.run([BUILD / 'ziran-compile', 'build', SOURCE, '-o', image], env=env,
                       check=True, stdout=subprocess.DEVNULL)
        wanted = chromium(directory)
        with private_display():
            for dpi, scale in SCALES.items():
                resource(dpi)
                with Window(image, directory) as window:
                    assert window.size() == (int(WIDTH * scale), int(HEIGHT * scale))
                    screen = window.lines('screen')[0]
                    assert f'"width":{round(1000 / scale)},' in screen, screen
                    assert f'"scale":{scale}' in screen, screen
                    picture = window.shot(f'{shots or directory}/window-{dpi}.png')
                    compare(picture, wanted[dpi], scale)
                    click_edges(window, picture, scale)
                    window.tool('mousemove', '--window', window.id, int(150 * scale),
                                int(167 * scale), 'click', '1', 'type', ' text')
                    window.until(lambda: window.lines('typed')[-1:] == ['Typed text'])
                print(f'PASS {dpi} DPI')
            resource(192)
            with Window(image, directory, GDK_SCALE='2') as window:
                assert window.size() == (802, 602), 'one source, not both'
            resource(96)
            with Window(image, directory) as window:
                change_while_running(window, wanted, directory, shots)
                resource(144)
                time.sleep(0.4)
            print('PASS changes while running')


if __name__ == '__main__':
    main()
