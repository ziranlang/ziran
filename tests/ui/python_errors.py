"""An exception that a handler of a Python window raises ends the program with CPython's
words for it, and names the function and its line. The browser shows the same words. Needs Xvfb.

Run: python3 tests/ui/python_errors.py
"""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

from snackbar import BUILD, ROOT, RUNNER

COMPILER = os.environ.get('ZIRAN_COMPILER', str(BUILD / 'ziran-compile'))
# What each button gives: status, the first line, and its place in the trace.
ENDS = [(1, 'ziran: ValueError: no 0', 'main.py:21: in value'), (1, "ziran: Own: ('mine', 2)", 'main.py:24: in own'),
        (1, 'ziran: Odd: <exception str() failed>', 'main.py:27: in odd'),
        (1, 'ziran: IndexError: list index out of range', 'main.py:30: in index'), (3, 'bye', None)]


def click(image, button):
    """Clicks one button; gives the program's status and what it wrote."""
    env = {key: value for key, value in os.environ.items()
           if key not in ('WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    server = subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '800x600x24', '-nolisten', 'tcp'],
                              stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    env.update(DISPLAY=':' + server.stdout.readline().strip(), HARMONY_DESKTOP_RECOVERY='0')
    app = subprocess.Popen([RUNNER, image], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)

    def tool(*arguments):
        return subprocess.run(['xdotool', *arguments], env=env, capture_output=True, text=True).stdout

    try:
        end = time.monotonic() + 15
        while not (found := tool('search', '--onlyvisible', '--name', '^errors$').split()):
            assert app.poll() is None and time.monotonic() < end, app.communicate()[0]
            time.sleep(0.05)
        time.sleep(0.5)
        tool('mousemove', '--window', found[-1], str(button * 60 + 30), '15', 'click', '1')
        text = app.communicate(timeout=20)[0]
        return app.returncode, text
    finally:
        app.kill()
        server.kill()
        server.wait()


if __name__ == '__main__':
    source = ROOT / 'tests/ui/python_errors/main.py'
    options = {'cwd': ROOT, 'check': True, 'stdout': subprocess.DEVNULL, 'env': {**os.environ, 'ZIRAN_ROOT': str(ROOT)}}
    with tempfile.TemporaryDirectory(prefix='errors-') as folder:
        image = Path(folder) / 'errors.zx'
        subprocess.run([COMPILER, 'build', source, '--target', 'zx', '-o', image], **options)
        for button, (status, first, function) in enumerate(ENDS):
            code, text = click(image, button)
            assert code == status and text.splitlines()[0] == first, (button, code, text)
            assert function is None or f'\t{function}\n' in text, (button, text)
        subprocess.run([COMPILER, 'build', source, '--target', 'web', '-o', Path(folder) / 'page/index'], **options)
        browser = {**os.environ, 'CHROMIUM': os.environ.get('CHROMIUM') or shutil.which('chromium')}
        for button, (_, first, function) in enumerate(ENDS):
            if function:
                said = json.loads(subprocess.run(
                    ['node', ROOT / 'tests/ui/python_errors.mjs', Path(folder) / 'page', str(button * 60 + 30)],
                    env=browser, check=True, capture_output=True, text=True).stdout)
                assert any(first.removeprefix('ziran: ') in line for line in said), (button, said)
    print(f'PASS {len(ENDS)} handlers of a Python window end it with their own words, on Linux and in Chromium')
