"""Texts and fields of React Native run like their first letter and stand on its side.

Its TextLayoutManager for Android takes the direction of a text from its first letter and the
side from the view around it. A field of Android stands on the side where its text begins.
First: make build/ziran-ui
Then: tools/private-app python3 tests/ui/react_text_direction.py
"""
import os
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
# A field cuts off the last column of pixels.
WIDTH, HALF, LINE = 299, 144, 24
NAMES = ['Hebrew text', 'Latin text in a view from the right', 'number before Hebrew',
         'first line', 'second line', 'field']
env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))


def tool(*words):
    return subprocess.run(words, env=env, check=True, capture_output=True).stdout


def place(line):
    """The first and last row and column with a letter."""
    dark = [divmod(at // 3, WIDTH) for at in range(0, len(line), 3) if line[at + 1] < 100]
    rows, columns = zip(*dark) if dark else ([0], [0])
    return min(rows), max(rows), min(columns), max(columns)


with tempfile.TemporaryDirectory(prefix='ziran-direction-') as folder:
    picture = Path(folder) / 'window.png'
    app = subprocess.Popen([ROOT / 'build/ziran-compile', 'run', 'tests/ui/react_text_direction.tsx'],
                           cwd=ROOT, env=env)
    try:
        window = tool('xdotool', 'search', '--sync', '--onlyvisible', '--name',
                      '^Text direction$').split()[0].decode()
        deadline = time.monotonic() + 10
        while True:
            tool('import', '-window', window, picture)
            raw = tool('convert', picture, '-crop', f'{WIDTH}x{2 * HALF}+0+0', '-depth', '8', 'rgb:-')
            lines = [raw[3 * WIDTH * LINE * n:3 * WIDTH * LINE * (n + 1)] for n in range(12)]
            wrong = [name for name, ours, wanted in zip(NAMES, lines, lines[6:])
                     if ours != wanted or min(ours) > 100]
            if not wrong:
                break
            assert time.monotonic() < deadline, 'not as wanted: ' + ', '.join(
                f'{name} at {place(ours)}, not {place(wanted)}'
                for name, ours, wanted in zip(NAMES, lines, lines[6:]) if name in wrong)
            time.sleep(.2)
    finally:
        app.terminate()
        app.wait(10)
print(f'PASS {len(NAMES)} texts of React Native run and stand as on Android')
