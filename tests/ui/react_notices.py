"""Alert, ToastAndroid and Clipboard on a desktop, and the ground below short contents.

A page opens a dialog with two buttons. The right one copies a text and shows a message
that leaves by itself.
"""
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[2]
WIDTH, HEIGHT = 400, 600


def picture():
    data = subprocess.check_output(['import', '-window', 'root', '-depth', '8', 'rgb:-'])
    if folder := os.environ.get('NOTICES_PICTURES'):
        name = f'{folder}/notices-{time.monotonic():.1f}.png'
        subprocess.run(['import', '-window', 'root', name], check=True)
    return lambda x, y: tuple(data[(y * WIDTH + x) * 3:][:3])


def area(at, wanted):
    """The box around all pixels for which WANTED holds."""
    spots = [(x, y) for y in range(HEIGHT) for x in range(WIDTH) if wanted(at(x, y))]
    return spots and (min(x for x, _ in spots), min(y for _, y in spots),
                      max(x for x, _ in spots), max(y for _, y in spots))


def shows(wanted):
    """The first picture for which WANTED holds. A busy computer draws later."""
    end = time.monotonic() + 15
    while True:
        at = picture()
        if wanted(at) or time.monotonic() > end:
            return at
        time.sleep(0.1)


def inside():
    app = subprocess.Popen(['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
                            'modules/react/tests/notices.tsx'],
                           cwd=ROOT, text=True, stdout=subprocess.PIPE)
    try:
        line = lambda: app.stdout.readline().strip()
        assert line() == 'ready'
        page = shows(lambda at: at(200, 110) == (0, 255, 0))
        assert page(200, 50) == (0, 0, 255) and page(200, 110) == (0, 255, 0), page(200, 110)
        assert page(5, 595) == (0, 255, 0), page(5, 595)
        assert line() == 'asked'
        dialog = shows(lambda at: at(200, 250) == (255, 255, 255))
        # The page behind it gets 60% darker.
        dimmed = dialog(5, 595)
        assert dimmed[0] == dimmed[2] == 0 and abs(dimmed[1] - 102) < 3, dimmed
        left, top, right, bottom = area(dialog, lambda pixel: pixel == (255, 255, 255))
        assert right - left >= 279 and abs(left + right - WIDTH) < 4, (left, right)
        assert abs(top + bottom - HEIGHT) < 4, (top, bottom)
        teal = area(dialog, lambda pixel: pixel == (0, 133, 119))
        assert teal and teal[1] > (top + bottom) / 2 and teal[2] > right - 60, teal
        subprocess.run(['xdotool', 'mousemove', str(right - 40), str(teal[1] + 5),
                        'click', '1'], check=True)
        assert [line() for _ in range(3)] == ['delete', 'copied', 'toast']
        gray = lambda at: area(at, lambda pixel: pixel == (50, 50, 50))
        shown = shows(gray)
        assert shown(5, 595) == (0, 255, 0), 'the dialog has to leave'
        toast = gray(shown)
        assert toast and toast[1] > 450 and abs(toast[0] + toast[2] - WIDTH) < 6, toast
        assert not gray(shows(lambda at: not gray(at))), 'the text stays'
    finally:
        app.terminate()
        app.wait(20)
    print('PASS a dialog, a short message, the clipboard and the ground below contents')


if '--inside' in sys.argv:
    inside()
else:
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                          'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    subprocess.run([ROOT / 'tools/private-display', '-s', f'-screen 0 {WIDTH}x{HEIGHT}x24',
                    sys.executable, __file__, '--inside'], cwd=ROOT, env=env, check=True,
                   timeout=300)
