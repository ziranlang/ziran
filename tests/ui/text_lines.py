"""The styles of text-decoration, as a window on a private display draws them."""
import os
from pathlib import Path
import subprocess as sp
import sys
from time import monotonic, sleep

ROOT = Path(__file__).resolve().parents[2]
WIDTH, HEIGHT, ROW = 200, 280, 40


def picture():
    data = sp.check_output(['import', '-window', 'root', '-depth', '8', 'rgb:-'])
    return [tuple(data[at:at + 3]) for at in range(0, len(data), 3)]


def runs(image, y, color):
    """How long each stretch of COLOR in line Y is, and where it starts."""
    found, last = [], False
    for x in range(WIDTH):
        now = image[y * WIDTH + x] == color
        if now and not last:
            found.append([x, 0])
        if now:
            found[-1][1] += 1
        last = now
    return found


def check(image):
    red, blue = (255, 0, 0), (0, 0, 255)

    def lines(row, color=red):
        rows = range(row * ROW, (row + 1) * ROW)
        return {y - row * ROW: runs(image, y, color) for y in rows if runs(image, y, color)}

    solid = lines(0)
    assert len(solid) == 1 and len(next(iter(solid.values()))) == 1, solid
    y, [[left, width]] = next(iter(solid.items()))
    assert left == 0 and width > 60, solid
    assert lines(1) == {y: [[0, width]], y + 3: [[0, width]]}, lines(1)
    dots, dashes = lines(2), lines(3)
    assert min(dots) == y and len(dots) == 2, dots
    # A period of 4.5 pixels, a third of it filled.
    assert abs(len(dots[y]) - width / 4.5) <= 1 and {n for _, n in dots[y]} <= {1, 2}, dots
    top = min(dashes)
    assert top < y and len(dashes) == 2, dashes
    assert abs(len(dashes[top]) - width / 9) <= 1, dashes
    assert {n for _, n in dashes[top][:-1]} == {6}, dashes
    wave = lines(4)
    assert len(wave) > 3 and all(len(part) > 5 for part in list(wave.values())[1:-1]), wave
    # Each element keeps the color and the style of its own line.
    mixed, own = lines(5), lines(5, blue)
    assert len(mixed) == 1 and mixed[y][0][0] == 0, mixed
    assert len(own) == 2 and len(own[y]) > 5 and own[y][0][0] >= mixed[y][0][1], own
    assert not lines(6) and not lines(6, blue)


def inside():
    app = sp.Popen([ROOT / 'build/ziran-compile', 'run', 'tests/ui/text_lines.tsx'], cwd=ROOT)
    try:
        end, last = monotonic() + 120, None
        while monotonic() < end and app.poll() is None:
            now = picture()
            if (255, 0, 0) in now and now == last:
                break
            last = now
            sleep(0.3)
        if os.environ.get('LINES_PICTURE'):
            sp.run(['import', '-window', 'root', os.environ['LINES_PICTURE']], check=True)
        check(picture())
    finally:
        app.terminate()
        app.wait(timeout=5)


if len(sys.argv) > 1:
    inside()
    sys.exit()
env = {key: value for key, value in os.environ.items() if key not in (
    'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
sp.run([ROOT / 'tools/private-display', '-s', f'-screen 0 {WIDTH}x{HEIGHT}x24',
        sys.executable, __file__, '--inside'], cwd=ROOT, env=env, check=True, timeout=240)
print('PASS solid, double, dotted, dashed and wavy text lines')
