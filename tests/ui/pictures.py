"""Check that pictures keep one copy, near the size they are shown at, and never go blank.

tests/ui/pictures.tsx shows a list of large pictures. Wherever the list is scrolled to, every
picture in sight must be there at once; so must an icon in the text's color that is decoded
while nothing else happens. A zoomed picture gets its details, a picture used twice shows twice,
and all are there after another scale of the display and after the window was hidden. The memory
must stay far below what the decoded pictures would take.
Run: python3 tests/ui/pictures.py [--shots DIRECTORY]. Set PICTURES_RUNNER to use another runner.
"""
import argparse
import colorsys
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

from display_scale import Desktop, Picture, env, private_display
from snackbar import BUILD, ROOT

COUNT, WIDTH, HEIGHT = 60, 800, 400
WHOLE = COUNT * WIDTH * HEIGHT * 4 / 1048576
LIST, GAP = (0x12, 0x34, 0x56), 4


def color(i):
    return tuple(round(255 * part) for part in colorsys.hsv_to_rgb(i * 7 % COUNT / COUNT, 1, .9))


def pictures(folder):
    (folder / 'pictures').mkdir(parents=True)
    for i in range(COUNT):
        name = f'{i:03}.' + ('png', 'jpg', 'webp')[i % 3]
        subprocess.run(['convert', '-size', f'{WIDTH}x{HEIGHT}', 'xc:rgb(%d,%d,%d)' % color(i),
                        '-quality', '95', folder / 'pictures' / name], check=True)
    subprocess.run(['convert', '-size', '2x1', 'xc:black', '-fill', 'white', '-draw', 'point 0,0',
                    '-write', 'mpr:two', '+delete', '-size', f'{WIDTH}x{HEIGHT}', 'tile:mpr:two',
                    folder / 'pictures/stripes.png'], check=True)


def near(a, b, most=12):
    return max(abs(x - y) for x, y in zip(a, b)) <= most


class Window:
    def __init__(self, package, log):
        runner = package / 'under-test'
        shutil.copy(os.environ.get('PICTURES_RUNNER', package / 'ziran-ui'), runner)
        self.log, self.folder = log, package
        self.process = subprocess.Popen(
            ['stdbuf', '-oL', runner, '--config', package / 'launch.json', package / 'main.zx'],
            cwd=package, env=env, stdout=log.open('w'), stderr=subprocess.STDOUT)
        self.id = self.until(lambda: self.tool('search', '--onlyvisible', '--name',
                                               '^Pictures$').split(), 'a window')[-1]
        self.tool('windowmove', self.id, 0, 0)

    def tool(self, *arguments):
        return subprocess.run(['xdotool', *map(str, arguments)], env=env, text=True,
                              capture_output=True).stdout

    def until(self, ready, what, seconds=20):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            assert self.process.poll() is None, self.log.read_text()[-2000:]
            value = ready()
            if value:
                return value
            time.sleep(0.03)
        raise AssertionError(f'{what} did not come: {self.log.read_text()[-2000:]}')

    def shot(self, name='shot'):
        path = self.folder / f'{name}.png'
        subprocess.run(['import', '-window', self.id, path], env=env, check=True)
        return Picture(path)

    def memory(self):
        text = Path(f'/proc/{self.process.pid}/smaps_rollup').read_text()
        return int(re.search(r'^Pss: +(\d+)', text, re.M)[1]) / 1024

    def close(self):
        self.process.terminate()
        self.process.wait(timeout=10)


def listed(picture, scale=1):
    """The numbers of the pictures in sight. Between two there is only the gap."""
    seen, empty = [], 0
    known = {color(i): i for i in range(COUNT)}
    for y in range(int(240 * scale)):
        found = picture.at(int(100 * scale), y)
        if near(found, LIST):
            empty += 1
            assert empty <= GAP * scale + 1, f'a picture is missing at {y}'
            continue
        empty = 0
        number = next((i for shade, i in known.items() if near(found, shade)), None)
        if number is not None and number not in seen[-1:]:
            seen.append(number)
    assert seen == list(range(seen[0], seen[0] + len(seen))) and len(seen) >= 2, seen
    return seen


def rest(picture, scale=1):
    """The picture that is there twice, and the icon."""
    at = lambda x, y: picture.at(int(x * scale), int(y * scale))
    return near(at(240, 120), color(0)) and near(at(280, 120), (255, 0, 0))


def contrast(picture, scale=1):
    row = [picture.at(x, int(50 * scale))[0] for x in range(int(230 * scale), int(400 * scale))]
    return max(row) - min(row)


def check(window):
    window.until(lambda: f'read {COUNT + 1}' in window.log.read_text(), 'the files')
    empty = window.memory()
    # The screen shows the first scene with pictures only when they are all in it.
    first = window.until(lambda: near((shown := window.shot()).at(100, 50), color(0)) and shown,
                         'the first picture')
    assert listed(first)[0] == 0, 'the first pictures'
    # Nothing but time passes: no pointer, no key.
    window.until(lambda: rest(window.shot()), 'the icon', 3)
    window.until(lambda: 'settled' in window.log.read_text(), 'the frames')
    print('PASS start')

    start = window.memory()
    assert start - empty < WHOLE / 2, (empty, start)
    window.tool('mousemove', '--window', window.id, 100, 100)
    most, places = start, set()
    # Step by step to the end, then in jumps of about five windows.
    for button, turns, steps in ((5, 50, 3), (4, 7, 25), (5, 7, 25), (4, 7, 25)):
        for _ in range(turns):
            window.tool('click', '--repeat', steps, '--delay', 1, button)
            places.update(listed(window.shot()))
            most = max(most, window.memory())
    assert len(places) == COUNT, sorted(set(range(COUNT)) - places)
    assert max(places) == COUNT - 1 and listed(window.shot())[0] == 0
    assert most - start < WHOLE / 4, (start, most)
    print(f'PASS scrolling: {empty:.0f} MiB without pictures, {start:.0f} with, at most {most:.0f}')

    assert contrast(window.shot()) < 40, 'stripes as wide as half a pixel are gray'
    window.tool('mousemove', '--window', window.id, 240, 270, 'click', 1)
    deadline = time.monotonic() + 5
    while contrast(window.shot()) < 200:
        shown = window.shot().at(300, 50)
        assert max(shown) > 60, f'the picture went blank while it was enlarged: {shown}'
        assert time.monotonic() < deadline, 'an enlarged picture has no details'
    print('PASS zoom')
    window.tool('click', 1)

    desktop = Desktop(env['DISPLAY'])
    for dpi in (192, 96):
        desktop.publish(dpi=dpi)
        scale = dpi / 96
        window.until(lambda: window.shot().width == 420 * scale, 'the other scale')
        window.until(lambda: rest(window.shot(), scale), 'the icon')
        listed(window.shot(f'{dpi}-dpi'), scale)
    desktop.close()
    print('PASS other scales')

    window.tool('windowunmap', window.id)
    time.sleep(.5)
    window.tool('windowmap', window.id)
    time.sleep(.5)
    shown = window.shot('back')
    assert listed(shown) and rest(shown), 'after the window was hidden'
    print('PASS window that comes back')


def build(package, folder):
    folder.mkdir()
    page = (ROOT / 'tests/ui/pictures.tsx').read_text()
    (folder / 'main.tsx').write_text(page.replace('PICTURES', f'{package.resolve()}/pictures'))
    (folder / 'ziran.toml').touch()
    subprocess.run(['convert', '-size', '64x64', 'xc:#000000ff', folder / 'icon.png'], check=True)
    subprocess.run([BUILD / 'ziran-compile', 'package', folder / 'main.tsx', '-o', package],
                   env=env, check=True, stdout=subprocess.DEVNULL)
    pictures(package)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shots', type=Path)
    parser.add_argument('--package', type=Path, help='keep the built page there, or use it')
    arguments = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='pictures-') as directory:
        package = arguments.package or Path(directory) / 'package'
        if not (package / 'launch.json').exists():
            build(package, Path(directory) / 'app')
        with private_display():
            window = Window(package, Path(directory) / 'log')
            try:
                check(window)
            finally:
                if arguments.shots:
                    arguments.shots.mkdir(parents=True, exist_ok=True)
                    for shot in package.glob('*.png'):
                        shutil.copy(shot, arguments.shots)
                window.close()


if __name__ == '__main__':
    main()
