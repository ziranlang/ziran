"""Check Compose gradients, borders and bundled images in a Ziran window on a private display.

Expected colors follow Compose geometry. The linear gradient is sampled off its diagonal,
where a CSS corner keyword would give a different color on this 2:1 box.
Run: python3 -B tests/compiler/kotlin_compose/brushes.py [--shot FILE]
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SIZE = 200, 500


def capture(directory):
    image, picture = Path(directory) / 'brushes.zx', Path(directory) / 'brushes.png'
    hidden = 'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'
    env = {key: value for key, value in os.environ.items() if key not in hidden}
    env.update(ZIRAN_ROOT=str(ROOT), HARMONY_DESKTOP_RECOVERY='0')
    built = subprocess.run([ROOT / 'build/ziran-compile', 'build', HERE / 'brushes.tsx', '-o', image],
                           env=env, capture_output=True, text=True, timeout=90)
    assert built.returncode == 0, built.stdout + built.stderr
    env['DISPLAY'] = display = f':{90 + os.getpid() % 900}'
    server = subprocess.Popen(['Xvfb', display, '-screen', '0', '640x640x24', '-nolisten', 'tcp'],
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    window = None
    log = Path(directory) / 'log'
    try:
        end = time.monotonic() + 5
        while not Path(f'/tmp/.X11-unix/X{display[1:]}').exists() and time.monotonic() < end:
            time.sleep(.05)
        with log.open('w') as output:
            window = subprocess.Popen([os.environ.get('ZIRAN_RUN', ROOT / 'build/ziran-ui'), image],
                                      env=env, stdout=output, stderr=subprocess.STDOUT)
        end, found = time.monotonic() + 10, ''
        while not found:
            assert window.poll() is None, f'window exited {window.poll()}\n{log.read_text()}'
            assert time.monotonic() < end, f'no window\n{log.read_text()}'
            found = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', 'Compose brushes'],
                                   env=env, capture_output=True, text=True).stdout
            time.sleep(.05)
        time.sleep(1)
        assert window.poll() is None, log.read_text()
        subprocess.run(['import', '-window', found.split()[-1], picture], env=env, check=True)
    finally:
        for process in (window, server):
            if process:
                process.terminate()
                process.wait(10)
    return picture


def main(shot):
    with tempfile.TemporaryDirectory(prefix='brushes-') as directory:
        picture = capture(directory)
        if shot:
            shot.write_bytes(picture.read_bytes())
        raw = subprocess.run(['convert', picture, '-crop', f'{SIZE[0]}x{SIZE[1]}+0+0', '-depth', '8',
                              'rgb:-'], capture_output=True, check=True).stdout
    assert len(raw) == SIZE[0] * SIZE[1] * 3, 'the picture is too small'

    def at(x, y):
        start = (y * SIZE[0] + x) * 3
        return tuple(raw[start:start + 3])

    def linear(x, y):
        # Project onto the vector from (0, 0) to (200, 100).
        t = ((x + .5) * 200 + (y + .5) * 100) / (200 ** 2 + 100 ** 2)
        return round(255 * (1 - t)), round(255 * t), 0

    def radial(x, y, color):
        t = min(1, ((x + .5 - 100) ** 2 + (y + .5 - 50) ** 2) ** .5 / 40)
        return tuple(round(c + (255 - c) * t) for c in color)

    checks = [('linear', at(x, y), linear(x, y)) for x, y in
              [(100, 50), (150, 45), (30, 70), (170, 60), (60, 90)]]
    # The border keeps its place inside the box and leaves the padding alone.
    checks += [('border', at(x, y), (0, 0, 255)) for x, y in [(1, 50), (198, 50), (100, 1), (100, 98)]]
    checks += [('content', at(x, 22), (255, 255, 255)) for x in (19, 180)]
    checks += [('before content', at(16, 22), linear(16, 22))]
    checks += [('corner clip', at(2, 2), (0, 0, 0)), ('corner clip', at(197, 97), (0, 0, 0))]
    for top, color in [(200, (255, 0, 0)), (300, (0, 0, 255))]:
        checks += [(f'radial {top}', at(x, top + y), radial(x, y, color)) for x, y in
                   [(100, 50), (120, 50), (100, 30), (75, 60)]]
        checks += [('outside circle', at(100, top + 5), (0, 0, 0))]
    # 14 + 20 rows for the first strip, then a row split evenly.
    checks += [('padded height', at(50, y), color) for y, color in
               [(416, (0, 255, 0)), (432, (0, 255, 0)), (436, (255, 0, 0))]]
    checks += [('weights', at(x, 440), color) for x, color in [(98, (255, 0, 0)), (102, (0, 0, 255))]]
    wrong = [f'{name}: {actual}, expected {expected}' for name, actual, expected in checks
             if any(abs(a - b) > 4 for a, b in zip(actual, expected))]
    # Opposite sides of the picture differ, and the overlay reaches the night color.
    if at(30, 110) == at(170, 110) or any(abs(a - b) > 6 for a, b in zip(at(100, 198), (12, 16, 34))):
        wrong.append(f'image: {at(30, 110)}, {at(170, 110)}, overlay {at(100, 198)}')
    assert not wrong, '\n'.join(wrong)
    print(f'PASS {len(checks) + 1} brush, border and image checks')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--shot', type=Path)
    main(parser.parse_args().shot)
