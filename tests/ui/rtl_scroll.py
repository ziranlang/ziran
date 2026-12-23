"""Boxes written from right to left begin at their right end and scroll to the left.

First: make build/ziran-ui
Then: tools/private-app python3 tests/ui/rtl_scroll.py
"""
import os
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))


def tool(*words):
    return subprocess.run(words, env=env, check=True, capture_output=True).stdout


with tempfile.TemporaryDirectory(prefix='ziran-rtl-') as folder:
    log, picture = Path(folder) / 'log', Path(folder) / 'window.png'
    with log.open('w') as output:
        app = subprocess.Popen(
            ['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run', 'tests/ui/rtl_scroll.tsx'],
            cwd=ROOT, env=env, stdout=output, stderr=subprocess.STDOUT)
    try:
        def wait(line):
            deadline = time.monotonic() + 30
            while line not in log.read_text().splitlines():
                assert time.monotonic() < deadline and app.poll() is None, (line, log.read_text())
                time.sleep(.05)

        def colors(*places):
            tool('import', '-window', window, picture)
            return [tool('convert', picture, '-crop', f'1x1+{x}+{y}', '-depth', '8', 'rgb:-').hex()
                    for x, y in places]

        def shows(places, wanted):
            deadline = time.monotonic() + 10
            while (found := colors(*places)) != wanted:
                assert time.monotonic() < deadline, (found, wanted)
                time.sleep(.1)

        def left(y, times):
            tool('xdotool', 'mousemove', '--window', window, '100', str(y), 'keydown', 'Shift',
                 'click', '--repeat', str(times), '--delay', '60', '4', 'keyup', 'Shift')

        wait('rows 0 5')
        window = tool('xdotool', 'search', '--sync', '--onlyvisible', '--name',
                      '^Rtl scroll$').split()[0].decode()
        # Another direction lays the row out again.
        tool('xdotool', 'mousemove', '--window', window, '100', '30', 'click', '1')
        wait('turned')
        # The first child of every row stands on the right.
        shows([(20, 30), (290, 30), (280, 80), (275, 160), (225, 160)],
              ['ff00ff', 'ff00ff', 'ffff00', 'ff0000', '00ff00'])
        wait('at 120')
        shows([(20, 80), (90, 80)], ['00ffff', 'ffff00'])
        left(80, 2)
        wait('at 216')
        left(160, 4)
        wait('rows 3 9')
        left(30, 9)
        wait('page at -400 of 400')
        shows([(20, 30), (240, 30), (260, 30)], ['000000'] * 3)
    finally:
        app.terminate()
        app.wait(20)
print('PASS rtl: rows begin on the right and scroll to the left, for pages and React Native')
