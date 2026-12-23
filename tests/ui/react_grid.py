"""A list with several columns builds only the tiles that come into its window.

tests/android/grid.tsx has 1,000 tiles in rows of three and tells after every movement how
many it built. 25 steps of the wheel move it by nine rows.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]


def inside():
    page = subprocess.Popen(
        ['timeout', '100', 'stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
         'tests/android/grid.tsx'], cwd=ROOT, stdout=subprocess.PIPE, text=True)

    def told(start):
        for line in page.stdout:
            if line.startswith(start):
                return line
        raise AssertionError(f'the page ended without {start!r}')

    told('ready')
    for swipe in range(3):
        for _ in range(25):
            subprocess.run(['xdotool', 'mousemove', '200', '150', 'click', '5'], check=True)
            time.sleep(0.016)
        line = told('glide')
        way, built = map(int, re.search(r'way=(\d+) built=(\d+)', line).groups())
        # The first movement also fills the window around the viewport.
        assert way == 1200 and built <= (90 if swipe == 0 else 60), line
    page.terminate()
    page.wait(20)
    print('PASS a grid builds the tiles that come into its window, and no other')


if __name__ == '__main__':
    if '--inside' in sys.argv:
        inside()
    else:
        env = {key: value for key, value in os.environ.items() if key not in (
            'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 411x800x24',
                        sys.executable, __file__, '--inside'], cwd=ROOT, env=env, check=True)
