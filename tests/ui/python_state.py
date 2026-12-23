"""A Python window whose types are known is written without Python's support code.
Click it and its general form side by side, on Linux and in Chromium: every picture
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
# Of the buttons up, down, grow and zero; -1 stands for no click.
CLICKS = [-1, 1, 1, 0, 0, 0, 2, 0, 2, 2, 2, 3, 0, 0, 0, 2, 0, 0]


def pictures(image, clicks):
    """The window's pictures, one after each click."""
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
        for button in clicks:
            if button >= 0:
                tool('mousemove', '--window', window, str(PLACES[button]), '16', 'click', '1')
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


PLACES = [14, 50, 95, 135]

if __name__ == '__main__':
    source = (ROOT / 'tests/ui/python_state/main.py').read_text()
    with tempfile.TemporaryDirectory(prefix='state-') as folder:
        images = []
        # A float makes the compiler take the general form.
        for name, text in (('plain', source), ('general', source + '\nHALF = 0.5\n')):
            path = Path(folder) / f'{name}.py'
            path.write_text(text)
            images.append(path.with_suffix('.zx'))
            subprocess.run([COMPILER, 'build', path, '--target', 'zx', '-o', images[-1]], cwd=ROOT, check=True,
                           env={**os.environ, 'ZIRAN_ROOT': str(ROOT)}, stdout=subprocess.DEVNULL)
        sizes = [image.stat().st_size for image in images]
        assert sizes[0] * 2 < sizes[1], sizes
        plain, general = (pictures(image, CLICKS) for image in images)
        pages = []
        for name in ('plain', 'general'):
            pages.append(Path(folder) / name)
            subprocess.run([COMPILER, 'build', Path(folder) / f'{name}.py', '--target', 'web', '-o', pages[-1] / 'index'],
                           cwd=ROOT, check=True, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)}, stdout=subprocess.DEVNULL)
        browser = {**os.environ, 'CHROMIUM': os.environ.get('CHROMIUM') or shutil.which('chromium')}
        places = json.dumps([PLACES[button] if button >= 0 else -1 for button in CLICKS])
        said = subprocess.run(['node', ROOT / 'tests/ui/python_state.mjs', places, *pages], env=browser, check=True,
                              capture_output=True, text=True).stdout.splitlines()
        assert len(said) == 2 and said[0] == said[1], said
        assert len(set(json.loads(said[0])['pictures'])) == len(set(general)), 'a click got lost in the browser'
    if len(sys.argv) > 1:
        for i, picture in enumerate(general):
            Path(sys.argv[1], f'{i:02}.rgb').write_bytes(picture)
    for i, (ours, expected) in enumerate(zip(plain, general)):
        assert ours == expected, f'picture {i} differs'
    assert len(set(general)) > len(CLICKS) * 2 // 3, 'the clicks did not reach the buttons'
    print(f'PASS {len(CLICKS)} pictures of a Python window are the same in both forms, on Linux and in Chromium; {sizes[0]} and {sizes[1]} bytes')
