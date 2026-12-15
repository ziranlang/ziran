"""Exercise window focus, keys and pointer crossings on a private display."""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path


def drive(program):
    def xdo(*args):
        return subprocess.check_output(['xdotool', *args], text=True, timeout=30).strip()

    root = re.search(r'Window id: (0x[0-9a-f]+)', subprocess.check_output(
        ['xwininfo', '-root'], text=True, env={**os.environ, 'LC_ALL': 'C'}))[1]
    with tempfile.TemporaryDirectory() as directory:
        sender = Path(directory) / 'send-drop'
        subprocess.run(['cc', '-std=c99', '-Wall', '-Werror', Path(__file__).with_name('drop.c'),
                        '-lX11', '-o', sender], check=True)
        paths = [Path(directory) / name for name in ('one file.txt', 'café.png')]
        for file in paths:
            file.touch()
        uris = ''.join(file.as_uri() + '\r\n' for file in paths)
        return exercise(program, xdo, root, sender, uris)


def exercise(program, xdo, root, sender, uris):
    with subprocess.Popen(program) as app:
        try:
            window = xdo('search', '--sync', '--onlyvisible', '--name', '^Await escape$')
            subprocess.run([sender, window, uris], check=True, timeout=6)
            xdo('windowfocus', '--sync', window, 'mousemove', '--window', window, '23', '14',
                'key', 'Escape', 'windowfocus', '--sync', root)
            xdo('search', '--sync', '--onlyvisible', '--name', '^Await A$')
            xdo('mousemove', '5', '5', 'key', 'a')
            return app.wait(timeout=20)
        finally:
            if app.poll() is None:
                app.kill()


if __name__ == '__main__':
    if os.environ.get('DISPLAY'):
        raise SystemExit('Start without a desktop display')
    env = {**os.environ, 'HARMONY_DESKTOP_RECOVERY': '0'}
    for name in ('WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(name, None)
    sys.exit(subprocess.call(['xvfb-run', '-a', sys.executable, '-c',
        'import runpy, sys; sys.exit(runpy.run_path(sys.argv[1])["drive"](sys.argv[2:]))',
        str(Path(__file__).resolve()), *sys.argv[1:]], env=env))
