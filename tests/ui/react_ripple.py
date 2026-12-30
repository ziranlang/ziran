"""The ripple of a pressed control, as a window shows it: below or above the contents,
inside the box or past it, and gone after the release."""
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
WIDTH, HEIGHT = 400, 300
WHITE, RED, GREEN, PINK = (255, 255, 255), (255, 0, 0), (0, 255, 0), (255, 127, 127)
GRAY = (224, 224, 224)
# Column, row, what the middle shows, what the corner shows, and the place past the box.
CASES = [
    (0, 0, GREEN, RED), (1, 0, RED, RED), (2, 0, RED, WHITE), (3, 0, PINK, WHITE),
    (0, 1, GREEN, RED), (1, 1, RED, RED), (2, 1, GRAY, GRAY),
]


def tool(*words):
    subprocess.run(['xdotool', *map(str, words)], check=True)


def picture():
    data = subprocess.check_output(['import', '-window', 'root', '-depth', '8', 'rgb:-'])
    return lambda x, y: tuple(data[(y * WIDTH + x) * 3:(y * WIDTH + x) * 3 + 3])


def near(found, wanted):
    return all(abs(a - b) <= 2 for a, b in zip(found, wanted))


def shows(places, seconds=15):
    """Waits until the window shows these colors."""
    end = time.monotonic() + seconds
    while True:
        at = picture()
        found = {place: at(*place) for place in places}
        if all(near(found[place], places[place]) for place in places):
            return at
        assert time.monotonic() < end, (found, places)
        time.sleep(.1)


def inside():
    app = subprocess.Popen(['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
                            'modules/react/tests/ripple.tsx'],
                           cwd=ROOT, text=True, stdout=subprocess.PIPE)
    clock = threading.Timer(300, app.kill)
    clock.start()
    assert app.stdout.readline() == 'ready\n'
    shows({(50, 50): GREEN, (150, 50): GREEN})
    for column, row, middle, corner in CASES:
        x, y = column * 100, row * 100
        tool('mousemove', x + 50, y + 80 if column != 2 or row else 60)
        tool('mousedown', 1)
        # The rounded box and the ripple with a radius leave the corner free.
        at = shows({(x + 50, y + 50): middle, (x + 4, y + 4): corner,
                    **({(x + 18, y + 50): RED, (x + 12, y + 50): WHITE}
                       if (column, row) == (2, 0) else {})})
        assert at((x + 150) % WIDTH, 250) == WHITE
        tool('mouseup', 1)
        empty = GREEN if middle in (GREEN, RED) and (column, row) != (2, 0) else WHITE
        shows({(x + 50, y + 50): empty, (x + 4, y + 4): WHITE})
    clock.cancel()
    app.terminate()
    app.wait(20)
    print('PASS the ripple of a press')


if '--inside' in sys.argv:
    inside()
else:
    env = {k: v for k, v in os.environ.items()
           if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    subprocess.run([ROOT / 'tools/private-display', '-s', f'-screen 0 {WIDTH}x{HEIGHT}x24',
                    sys.executable, __file__, '--inside'],
                   env={**env, 'ZIRAN_ROOT': str(ROOT), 'HARMONY_DESKTOP_RECOVERY': '0',
                        'LIBGL_ALWAYS_SOFTWARE': '1', 'LP_NUM_THREADS': '2'},
                   check=True, timeout=500)
