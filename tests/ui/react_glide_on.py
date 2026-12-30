"""The window goes on with a scroll while the program is busy.

tests/android/glide_on.tsx scrolls from its first row, a red one, to its 20th, a green one,
and blocks the program for 1.5 seconds in the middle of the way.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
RED, GREEN, BLUE, BLACK, WHITE = 'ff0000', '00ff00', '0000ff', '000000', 'ffffff'


def column(x):
    """The colors of the window at X, from top to bottom."""
    pixels = subprocess.run(
        ['import', '-window', 'root', '-crop', f'1x300+{x}+0', '-depth', '8', 'rgb:-'],
        capture_output=True, check=True).stdout.hex()
    return [pixels[at:at + 6] for at in range(0, len(pixels), 6)]


def inside(directory):
    log = Path(directory) / 'log'
    with open(log, 'w') as out:
        page = subprocess.Popen(
            ['timeout', '370', 'stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
             'tests/android/glide_on.tsx'], cwd=ROOT, stdout=out, stderr=subprocess.STDOUT)

    def wait(word, timeout=30):
        end = time.monotonic() + timeout
        while word not in log.read_text():
            if time.monotonic() >= end or page.poll() is not None:
                raise AssertionError((word, page.poll(), log.read_text()))
            time.sleep(0.01)

    try:
        # The host may still be building before the first frame.
        wait('ready', timeout=300)
        wait('busy at')
        # The frame of the list, its round corners and the clips of the rows hold.
        shown = [GREEN] * 50 + [BLUE] * 50 + [RED] * 50 + [GREEN] * 50
        rows = [WHITE] * 20 + shown + [WHITE] * 80
        labels = [WHITE] * 20 + [BLACK] * 200 + [WHITE] * 80
        end = time.monotonic() + 1
        while (found := column(50)) != rows:
            assert time.monotonic() < end, found
        found, corner = column(120), column(1)[20:23]
        assert 'free' not in log.read_text(), 'the program was free again too early'
        assert found == labels, found
        assert corner == [WHITE] * 3, corner
        wait('free')
        time.sleep(0.3)
        assert column(50) == rows and column(120) == labels
    finally:
        page.terminate()
        page.wait(20)
    print('PASS the window goes on with a scroll while the program is busy')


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
