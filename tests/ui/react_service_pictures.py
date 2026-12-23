"""React's Image shows pictures that a service of the app opened, with onLoad and without.

Run: python3 tests/ui/react_service_pictures.py
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
PAGE = ROOT / 'tests/ui/react_service_pictures.tsx'
RED, GREEN = (254, 0, 0), (0, 128, 1)


def colors():
    """The middles of the two photos."""
    data = subprocess.run(['import', '-window', 'root', '-crop', '1x300+100+0', '-depth', '8', 'rgb:-'],
                          check=True, capture_output=True).stdout
    return [tuple(data[y * 3:][:3]) for y in (100, 210)]


def near(found, wanted):
    return all(abs(a - b) < 4 for pair in zip(found, wanted) for a, b in zip(*pair))


def wait_for(ready, what, seconds=60):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        value = ready()
        if value:
            return value
        time.sleep(0.05)
    raise AssertionError(f'{what}: {colors()}')


def click():
    subprocess.run(['xdotool', 'mousemove', '100', '20', 'click', '1'], check=True)


def inside(folder):
    (folder / 'photos').mkdir()
    for name, color in (('a', 'red'), ('b', 'green')):
        subprocess.run(['convert', '-size', '6000x3000', f'xc:{color}', '-quality', '95',
                        folder / f'photos/{name}.jpg'], check=True)
    source, log = PAGE.with_name(f'react_service_pictures-{os.getpid()}.tsx'), folder / 'log'
    try:
        source.write_text(PAGE.read_text().replace('PICTURES', str(folder / 'photos')))
        app = subprocess.Popen(['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run', source],
                               cwd=ROOT, stdout=log.open('w'), stderr=subprocess.STDOUT)
        try:
            window = wait_for(lambda: subprocess.run(
                ['xdotool', 'search', '--onlyvisible', '--name', '^Service pictures$'],
                capture_output=True, text=True).stdout.split(), 'the window')[-1]
            subprocess.run(['xdotool', 'windowmove', window, '0', '0'], check=True)
            # The page shows the photos once their files are read.
            wait_for(lambda: click() or time.sleep(.2) or near(colors(), (RED, GREEN)), 'the photos', 30)
            assert 'loaded\n' in log.read_text(), log.read_text()
        except BaseException:
            print(log.read_text()[-3000:])
            raise
        finally:
            app.terminate()
            app.wait(10)
    finally:
        source.unlink(missing_ok=True)
    print('PASS Image shows the pictures of a service')


if '--inside' in sys.argv:
    with tempfile.TemporaryDirectory(prefix='service-pictures-') as directory:
        inside(Path(directory))
else:
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x400x24', sys.executable,
                    Path(__file__).resolve(), '--inside'], check=True)
