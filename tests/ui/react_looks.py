"""React Native's filters, blending, hidden backs, boxShadow, elevation, gradients, transformOrigin, text shadows and the
vertical place of a text, as a window shows them."""
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile
from time import monotonic, sleep

ROOT = Path(__file__).resolve().parents[2]
WIDTH, HEIGHT = 400, 400


def picture():
    data = sp.check_output(['import', '-window', 'root', '-depth', '8', 'rgb:-'])
    return [data[at:at + 3] for at in range(0, len(data), 3)]


def cells(image):
    """The pixels of each square of 100, by x and y."""
    return [lambda x, y, left=left, top=top: tuple(image[(top + y) * WIDTH + left + x])
            for top in range(0, HEIGHT, 100) for left in range(0, WIDTH, 100)]


def dark(cell, rows):
    return sum(max(cell(x, y)) < 100 for y in rows for x in range(100))


def check(image):
    white = (255, 255, 255)
    shadow, raised, blue, gradient, aside, blurred, bottom, middle, scaled, sharp, soft_picture, fading, inverted, blended, turned, dropped = cells(image)
    assert shadow(75, 75) == (255, 0, 0) and shadow(50, 50) == white, shadow(75, 75)
    assert shadow(25, 25) == white and shadow(85, 85) == white, shadow(85, 85)
    # The light comes from above, so that the shadow is stronger below.
    under, over = raised(50, 73), raised(50, 27)
    assert under[0] == under[1] == under[2] < over[0] < 255, (under, over)
    assert raised(5, 5) == white, raised(5, 5)
    under = blue(50, 73)
    assert under[2] == 255 and under[0] == under[1] < 240, under
    left, right = gradient(3, 50), gradient(96, 50)
    assert left[0] > 235 and left[2] < 20 and right[2] > 235 and right[0] < 20, (left, right)
    greens = [y for y in range(100) for x in range(100) if aside(x, y) == (0, 255, 0)]
    assert greens and min(greens) > 45 and dark(aside, range(45)), greens[:3]
    soft = [blurred(x, y) for y in range(100) for x in range(100)]
    reds = {color for color in soft if color[0] == 255 and color[1] == color[2] < 250}
    assert len(reds) > 20 and (255, 0, 0) not in reds, len(reds)
    assert not dark(bottom, range(60)) and dark(bottom, range(70, 100))
    assert not dark(middle, range(30)) and not dark(middle, range(70, 100))
    assert dark(middle, range(30, 70))
    green = (0, 255, 0)
    assert scaled(2, 2) == green and scaled(78, 78) == green and scaled(85, 40) == white
    assert max(sharp(48, 50)) < 5 and min(sharp(51, 50)) > 250, (sharp(48, 50), sharp(51, 50))
    # Two means over 21 pixels reach 20 pixels to each side of the edge.
    row = [soft_picture(x, 50)[0] for x in range(100)]
    assert row == sorted(row) and row[28] == 0 and row[71] == 255, row
    assert 20 < row[40] < 50 and 110 < row[49] < 145, row
    # Both ends of a black list over white, for 20 and 40 pixels.
    column = [fading(50, y)[0] for y in range(100)]
    assert column[:21] == sorted(column[:21], reverse=True) and column[0] > 240, column
    assert column[60:] == sorted(column[60:]) and column[99] > 240, column
    assert not any(column[21:59]) and abs(column[10] - 121) < 8, column
    assert abs(column[80] - 131) < 8, column
    assert min(inverted(48, 50)) > 250 and max(inverted(51, 50)) < 5, inverted(48, 50)
    assert blended(10, 10) == (255, 128, 0) and blended(50, 50) == (128, 64, 0), blended(50, 50)
    # The back of a red square is hidden. A blue one only stands upside down.
    assert turned(50, 80) == white, turned(50, 80)
    assert (0, 0, 255) in [turned(50, y) for y in range(100)]
    assert (255, 0, 0) not in [turned(50, y) for y in range(100)]
    assert dropped(50, 50) == green and dropped(75, 75) == (255, 0, 0), dropped(75, 75)


def inside(image):
    app = sp.Popen([ROOT / 'build/ziran-compile', 'run', image])
    try:
        end, last = monotonic() + 90, None
        while monotonic() < end and app.poll() is None:
            now = picture()
            if len(now) == WIDTH * HEIGHT and len(set(now)) > 20 and now == last:
                break
            last = now
            sleep(0.3)
        if os.environ.get('LOOKS_PICTURE'):
            sp.run(['import', '-window', 'root', os.environ['LOOKS_PICTURE']], check=True)
        check(picture())
    finally:
        app.terminate()
        app.wait(timeout=5)


if len(sys.argv) > 1:
    inside(sys.argv[1])
    sys.exit()
env = {key: value for key, value in os.environ.items() if key not in (
    'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
with tempfile.TemporaryDirectory(prefix='ziran-react-looks-') as directory:
    image = Path(directory) / 'looks.zx'
    sp.run([ROOT / 'build/ziran-compile', 'build', 'modules/react/tests/looks.tsx',
            '-o', image], cwd=ROOT, env=env, check=True)
    sp.run([ROOT / 'tools/private-display', '-s', f'-screen 0 {WIDTH}x{HEIGHT}x24',
            sys.executable, __file__, image], cwd=ROOT, env=env, check=True, timeout=240)
print('PASS filters, blending, hidden backs, fading lists, shadows, elevation, gradients, origins, text shadows and places')
