"""Pull to refresh of React Native: a disc comes over the list, which stays where it is.
The page is tests/android/refresh.tsx."""
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]


def tool(*words):
    subprocess.run(['xdotool', *map(str, words)], check=True)


def picture():
    raw = subprocess.run(['import', '-window', 'root', '-crop', '400x300+0+0', '-depth',
                          '8', 'rgb:-'], stdout=subprocess.PIPE, check=True).stdout
    return lambda x, y: tuple(raw[(y * 400 + x) * 3:][:3])


def pull(far):
    tool('mousemove', 100, 100, 'mousedown', 1)
    for step in range(1, 11):
        tool('mousemove', 100, 100 + far * step // 10)
        time.sleep(0.03)


def disc(pixel):
    """The rows of the middle of the window that show the disc's ground."""
    return [y for y in range(300) if pixel(200, y) == (0, 255, 0)]


def inside():
    page = subprocess.Popen(
        ['timeout', '60', 'stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
         'tests/android/refresh.tsx'], cwd=ROOT, stdout=subprocess.PIPE)
    assert page.stdout.readline() == b'ready\n'
    os.set_blocking(page.stdout.fileno(), False)
    said = lambda: (page.stdout.read() or b'').decode().split()
    time.sleep(0.5)
    assert not disc(picture())

    pull(68)  # The disc comes half as far: 30 of the 64 points that it takes.
    time.sleep(0.3)
    pixel = picture()
    rows = disc(pixel)
    assert rows and 44 <= max(rows) <= 52, rows
    assert pixel(20, 10) == (0, 0, 255) and pixel(20, 30) == (255, 255, 255)
    tool('mouseup', 1)
    time.sleep(0.8)
    assert said() == [] and not disc(picture())

    pull(168)
    tool('mouseup', 1)
    time.sleep(0.9)
    rows = disc(picture())
    assert rows and min(rows) in (44, 45) and max(rows) in (82, 83), rows
    assert said() == ['refresh']
    time.sleep(1.8)
    assert said() == ['done'] and not disc(picture())
    page.terminate()
    page.wait(20)
    print('PASS pull to refresh')


if __name__ == '__main__':
    if '--inside' in sys.argv:
        inside()
    else:
        env = {key: value for key, value in os.environ.items() if key not in (
            'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 411x800x24',
                        sys.executable, __file__, '--inside'], cwd=ROOT, env=env, check=True)
