"""Absolutely placed parts of a list move with their row, and others stay.

A list whose rows contain such parts is shifted as it was drawn, without a new layout. A
timer that is due much later must not hold up the pictures of the wheel.
"""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def color(x, y):
    pixel = subprocess.run(
        ['import', '-window', 'root', '-crop', f'1x1+{x}+{y}', '-depth', '8', 'rgb:-'],
        capture_output=True, check=True).stdout
    return pixel.hex()


def wait(x, y, wanted, seconds=20.0):
    end = time.time() + seconds
    while (found := color(x, y)) != wanted:
        assert time.time() < end, f'{x},{y} is {found}, not {wanted}'
        time.sleep(0.05)


def inside(directory):
    log = Path(directory) / 'log'
    with open(log, 'w') as out:
        page = subprocess.Popen(
            ['timeout', '60', 'stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
             'tests/ui/absolute_rows.tsx'], cwd=ROOT, stdout=out, stderr=subprocess.STDOUT)
    wait(10, 10, 'ff0000')
    wait(210, 10, '00ff00')
    for x in 120, 320:
        subprocess.run(['xdotool', 'mousemove', str(x), '150', 'click', '5'], check=True)
    # One step is 48 pixels: the label of the first row ends at 2, the next begins at 52.
    wait(10, 30, '0000ff', 2)
    wait(10, 60, 'ff0000', 2)
    assert color(210, 10) == '00ff00' and color(210, 60) == 'ffff00'
    subprocess.run(['xdotool', 'mousemove', '10', '60', 'click', '1'], check=True)
    for _ in range(40):
        if 'row 1\n' in log.read_text():
            break
        time.sleep(0.05)
    assert log.read_text() == 'row 1\n', log.read_text()
    page.terminate()
    page.wait(20)
    print('PASS absolute parts move with their row, or stay with the box around the list')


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
