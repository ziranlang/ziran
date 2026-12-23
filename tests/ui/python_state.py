"""A Python window whose types are known is written without Python's support code.
Use it and its general form side by side, on Linux and in Chromium: every picture
must be the same.

Run: python3 tests/ui/python_state.py. Set ZIRAN_COMPILER to use another compiler.
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

from snackbar import BUILD, ROOT, RUNNER

COMPILER = os.environ.get('ZIRAN_COMPILER', str(BUILD / 'ziran-compile'))
# What to do in each program: -1 is nothing, a number clicks at that place in the row of
# buttons, and a text goes into the field.
UP, DOWN, GROW, ZERO = 14, 50, 95, 135
ADD, LATE, ONE, TWO = 17, 51, 79, 97
PROGRAMS = {
    'main': [-1, DOWN, DOWN, UP, UP, UP, GROW, UP, GROW, GROW, GROW, ZERO, UP, UP, UP, GROW, UP, UP],
    'todo': [-1, ADD, ONE, TWO, LATE, 'Tea', ADD, ONE, 'x y', ADD, LATE, 'more', ADD, 'six', ADD, LATE, 'Full', ADD],
}


def pictures(image, steps):
    """The window's pictures, one after each step."""
    env = {key: value for key, value in os.environ.items()
           if key not in ('WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    server = subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '800x600x24', '-nolisten', 'tcp'],
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    env.update(DISPLAY=':' + server.stdout.readline().strip(), HARMONY_DESKTOP_RECOVERY='0',
               XMODIFIERS='@im=none')
    app = subprocess.Popen([RUNNER, image], env=env)

    def tool(*arguments):
        return subprocess.run(['xdotool', *arguments], env=env, capture_output=True, text=True).stdout

    def picture():
        return subprocess.run(['import', '-window', window, 'rgb:-'], env=env, capture_output=True,
                              check=True).stdout

    try:
        end = time.monotonic() + 15
        while not (found := tool('search', '--onlyvisible', '--name', '^state$').split()):
            assert app.poll() is None and time.monotonic() < end, image
            time.sleep(0.05)
        window, taken = found[-1], []
        for step in steps:
            if isinstance(step, str):
                tool('mousemove', '--window', window, '70', '48', 'click', '1')
                tool('type', '--delay', '40', step)
                # Without focus the field has no blinking caret.
                tool('mousemove', '--window', window, '410', '290', 'click', '1')
            elif step >= 0:
                tool('mousemove', '--window', window, str(step), '16', 'click', '1')
                tool('mousemove', '--window', window, '410', '290')
            time.sleep(0.3)
            last = None
            while (now := picture()) != last:
                last = now
                time.sleep(0.15)
            taken.append(now)
        assert app.poll() is None, image
        return taken
    finally:
        for process in (app, server):
            process.kill()
            process.wait()


def compare(name, steps):
    source = (ROOT / f'tests/ui/python_state/{name}.py').read_text()
    built = {'cwd': ROOT, 'check': True, 'env': {**os.environ, 'ZIRAN_ROOT': str(ROOT)}, 'stdout': subprocess.DEVNULL}
    with tempfile.TemporaryDirectory(prefix='state-') as folder:
        images, pages = [], []
        # A float makes the compiler take the general form.
        for form, text in (('plain', source), ('general', source + '\nHALF = 0.5\n')):
            path = Path(folder) / f'{form}.py'
            path.write_text(text)
            images.append(path.with_suffix('.zx'))
            pages.append(Path(folder) / form)
            subprocess.run([COMPILER, 'build', path, '--target', 'zx', '-o', images[-1]], **built)
            subprocess.run([COMPILER, 'build', path, '--target', 'web', '-o', pages[-1] / 'index'], **built)
        sizes = [image.stat().st_size for image in images]
        assert sizes[0] * 2 < sizes[1], sizes
        plain, general = (pictures(image, steps) for image in images)
        browser = {**os.environ, 'CHROMIUM': os.environ.get('CHROMIUM') or shutil.which('chromium')}
        said = subprocess.run(['node', ROOT / 'tests/ui/python_state.mjs', json.dumps(steps), *pages], env=browser,
                              check=True, capture_output=True, text=True).stdout.splitlines()
    if len(sys.argv) > 1:
        for i, picture in enumerate(general):
            Path(sys.argv[1], f'{name}-{i:02}.rgb').write_bytes(picture)
    for i, (ours, expected) in enumerate(zip(plain, general)):
        assert ours == expected, f'{name}: picture {i} differs'
    assert len(said) == 2 and said[0] == said[1], said
    different = len(set(general))
    assert len(set(json.loads(said[0])['pictures'])) == different, f'{name}: the browser missed a step'
    assert different > len(steps) * 2 // 3, f'{name}: the steps did not reach the window'
    print(f'{name}: {len(steps)} pictures, {different} different; {sizes[0]} and {sizes[1]} bytes')


if __name__ == '__main__':
    for program in PROGRAMS.items():
        compare(*program)
    print('PASS Python windows are the same in both forms, on Linux and in Chromium')
