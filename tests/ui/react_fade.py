"""A photo that is decoded after its place is in sight appears bit by bit if it has a
fadeDuration, and at once if that is 0. Neither takes a second render.

Run: python3 tests/ui/react_fade.py
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
WHITE, BLACK = b'\xff' * 3, bytes(3)
PAGE = ROOT / 'tests/ui/react_fade.tsx'


def raw():
    return subprocess.run(['import', '-window', 'root', '-crop', '1x300+100+0', '-depth', '8', 'rgb:-'],
                          check=True, capture_output=True).stdout


def colors():
    """The red of the fading photo and of the other one, over blue."""
    data = raw()
    fading, plain = (tuple(data[y * 3:][:3]) for y in (100, 210))
    assert fading[1] < 8 and (abs(fading[0] + fading[2] - 255) < 12 or fading[0] == 0xff), fading
    return fading[0], plain[0]


def wait_for(ready, seconds=60):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        value = ready()
        if value:
            return value
        time.sleep(0.02)
    raise AssertionError('nothing came')


def click():
    subprocess.run(['xdotool', 'mousemove', '100', '20', 'click', '1'], check=True)


def inside(folder):
    (folder / 'photos').mkdir()
    for name in 'ab':
        subprocess.run(['convert', '-size', '6000x3000', 'xc:red', '-quality', '95',
                        folder / f'photos/{name}.jpg'], check=True)
    source, log = PAGE.with_name(f'react_fade-{os.getpid()}.tsx'), folder / 'log'
    try:
        source.write_text(PAGE.read_text().replace('PICTURES', str(folder / 'photos')))
        app = subprocess.Popen(['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run', source],
                               cwd=ROOT, stdout=log.open('w'), stderr=subprocess.STDOUT)
        try:
            window = wait_for(lambda: subprocess.run(
                ['xdotool', 'search', '--onlyvisible', '--name', '^Fade$'],
                capture_output=True, text=True).stdout.split())[-1]
            subprocess.run(['xdotool', 'windowmove', window, '0', '0'], check=True)
            time.sleep(1)
            # The page shows the photos once their files are read.
            wait_for(lambda: click() or time.sleep(.2) or raw()[100 * 3:][:3] not in (WHITE, BLACK))
            wait_for(lambda: colors()[1] > 250)
            seen = []
            wait_for(lambda: seen.append(colors()[0]) or seen[-1] > 250, 10)
            between = sorted({red for red in seen if 10 < red < 245})
            assert seen == sorted(seen) and len(between) > 5, seen
            time.sleep(.5)
            assert colors()[0] > 250
            click()
            time.sleep(.5)
            told = [line for line in log.read_text().splitlines() if line.startswith('renders')]
            assert told and set(told) == {'renders 2'}, log.read_text()
        except BaseException:
            print(log.read_text()[-3000:])
            raise
        finally:
            app.terminate()
            app.wait(10)
    finally:
        source.unlink(missing_ok=True)
    print(f'PASS a late photo appears in {len(between)} steps, without another render')


if '--inside' in sys.argv:
    with tempfile.TemporaryDirectory(prefix='react-fade-') as directory:
        inside(Path(directory))
else:
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x400x24', sys.executable,
                    Path(__file__).resolve(), '--inside'], check=True)
