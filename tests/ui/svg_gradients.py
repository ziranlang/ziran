"""Compare real ZX window pixels with analytic sRGB samples on a private X server."""
from contextlib import contextmanager
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / 'build'


@contextmanager
def open_directory(directory):
    fd = os.open(directory, os.O_DIRECTORY)
    try:
        yield f'/proc/{os.getpid()}/fd/{fd}'
    finally:
        os.close(fd)


def samples():
    for x in range(10, 310):
        t = (x + .5 - 10) / 150
        yield x, 35, (255*(1-t), 255*t, 0) if t < 1 else (255*(t-1), 255*(t-1), 255)
        yield x, 80, (255*min(1, max(0, (260-x-.5)/200)),)*3
    for y in range(100, 220):
        yield 50, y, (255*(.5 + .5*(y+.5-100)/120),)*3
    for x in range(120, 310, 3):
        for y in range(100, 170, 3):
            yield x, y, (127.5*((x+.5-120)/190 + (y+.5-100)/70),)*3
    yield 150, 200, (36, 104, 172)
    yield 170, 200, (170, 187, 204)
    yield 220, 200, (255, 255, 255)
    yield 5, 5, (255, 255, 255)


def badges():
    for i in range(1, 119):
        t = (i + .5)/120
        yield 20+i, 120, (255*(1-t), 0, 255*t)
        yield 240, 60+i, (0, 255*(1-t), 0)


def check(pixels, reference):
    assert len(pixels) == 320*240*3, len(pixels)
    errors = []
    for x, y, expected in reference():
        at = (y*320+x)*3
        actual = tuple(pixels[at:at+3])
        errors.append((max(abs(a-round(b)) for a, b in zip(actual, expected)), x, y, actual, expected))
    assert max(errors)[0] <= 2, max(errors)
    print(f'PASS {len(errors)} samples, maximum channel error {max(errors)[0]}')


def capture(image, reference, env):
    start = time.monotonic()
    runner = subprocess.Popen([BUILD / 'ziran-ui', image], env=env)
    try:
        while time.monotonic()-start < 12:
            assert runner.poll() is None, runner.returncode
            ids = subprocess.run(['xdotool', 'search', '--onlyvisible', '--name', 'Gradient pixels'],
                                 stdout=subprocess.PIPE, env=env).stdout.split()
            if ids:
                data = subprocess.check_output(['import', '-window', ids[-1], '-depth', '8', 'rgb:-'], env=env)
                if len(set(data)) > 8:
                    print(f'Launch through capture {(time.monotonic()-start)*1000:.1f} ms')
                    check(data, reference)
                    return
            time.sleep(.03)
        raise AssertionError('No gradient frame')
    finally:
        runner.terminate()
        runner.wait(10)


if __name__ == '__main__':
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), HARMONY_DESKTOP_RECOVERY='0')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    with tempfile.TemporaryDirectory(prefix='svg-gradients-') as directory:
        if '--web' in sys.argv:
            shot = Path(directory) / 'web.png'
            # Chromium's Unix socket must fit in 108 bytes, even in a long task directory.
            with open_directory(directory) as short:
                env['TMPDIR'] = short
                subprocess.run(['node', 'tests/ui/svg_gradients_web.mjs', shot], cwd=ROOT,
                               env=env, check=True)
            check(subprocess.check_output(['convert', shot, '-depth', '8', 'rgb:-']), samples)
        else:
            server = subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '800x600x24',
                                       '-nolisten', 'tcp'], stdout=subprocess.PIPE, env=env)
            try:
                display = int(server.stdout.readline())
                for name, reference in [('svg_gradients', samples), ('svg_gradient_badges', badges)]:
                    image = Path(directory) / f'{name}.zx'
                    subprocess.run([BUILD / 'ziran-compile', 'build', ROOT / f'tests/ui/{name}.tsx',
                                    '-o', image], cwd=ROOT, env=env, check=True)
                    capture(image, reference, dict(env, DISPLAY=f':{display}'))
            finally:
                server.terminate()
                server.wait(10)
