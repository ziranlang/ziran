"""A list that was scrolled draws its next rows together with the data that brings them.

tests/android/more.tsx has 40 rows and gets 200 more on the way to its end. React Native
draws the first of them with the new data, so that a glide doesn't reach an empty area.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def inside(directory):
    log = Path(directory) / 'log'
    with open(log, 'w') as out:
        page = subprocess.Popen(
            ['timeout', '60', 'stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
             'tests/android/more.tsx'], cwd=ROOT, stdout=out, stderr=subprocess.STDOUT)

    def wait(word):
        end = time.time() + 30
        while word not in log.read_text():
            assert time.time() < end and page.poll() is None, log.read_text()
            time.sleep(0.02)

    wait('ready')
    subprocess.run(['xdotool', 'mousemove', '200', '150'], check=True)
    subprocess.run(['xdotool', 'click', '--repeat', '40', '--delay', '16', '5'], check=True)
    wait('shown 240')
    page.terminate()
    page.wait(20)
    lines = log.read_text().splitlines()
    start = next(i for i, line in enumerate(lines) if line.startswith('draw 240'))
    drawn = lines[start:lines.index('shown 240')]
    rows = [int(line.split()[1]) for line in drawn if line.startswith('row ')]
    assert any(row >= 40 for row in rows), drawn
    print('PASS new rows come with the data that brings them')


if __name__ == '__main__':
    if '--inside' in sys.argv:
        with tempfile.TemporaryDirectory() as folder:
            inside(folder)
    else:
        env = {key: value for key, value in os.environ.items() if key not in (
            'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 411x800x24',
                        sys.executable, __file__, '--inside'], cwd=ROOT, env=env, check=True)
