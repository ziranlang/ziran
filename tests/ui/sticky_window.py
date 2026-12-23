"""A sticky heading stays, and is measured, at the top while the window scrolls,
and every button keeps its own look.

First: make build/ziran-ui
Then: tools/private-display python3 tests/ui/sticky_window.py
"""
import os
from pathlib import Path
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='ziran-sticky-') as folder:
    env = dict(os.environ, HOME=folder, XDG_DATA_HOME=folder, XDG_CONFIG_HOME=folder,
               HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none')
    env.pop('WAYLAND_DISPLAY', None)
    image, log = Path(folder) / 'sticky.zx', Path(folder) / 'log'
    subprocess.run([str(root / 'build/ziran-compile'), 'build',
                    str(root / 'tests/ui/sticky_window.tsx'), '-o', str(image)],
                   cwd=root, check=True, capture_output=True)
    with log.open('w') as output:
        app = subprocess.Popen(['stdbuf', '-oL', str(root / 'build/ziran-ui'), str(image)],
                               env=env, stdout=output, stderr=subprocess.STDOUT)
    try:
        window = subprocess.check_output(
            ['timeout', '20', 'xdotool', 'search', '--sync', '--onlyvisible', '--name',
             '^Sticky window$'], env=env, text=True).split()[0]

        def wait(ready):
            deadline = time.monotonic() + 20
            while time.monotonic() < deadline:
                lines = log.read_text().splitlines()
                if lines and ready(lines[-1].split()):
                    return lines[-1]
                time.sleep(.1)
            raise AssertionError(log.read_text())

        wait(lambda line: line == ['heading', '0', 'last', '760'])
        subprocess.run(['xdotool', 'mousemove', '--window', window, '180', '200', 'click',
                        '--repeat', '30', '--delay', '20', '5'], env=env, check=True)
        print(wait(lambda line: line == ['heading', '0', 'last', '240']))
        # The heading and its button, then a label and a button below them.
        expected = {'300+20': 'ff0000', '30+15': '0000ff', '50+270': 'ffffff',
                    '150+270': 'ffff00'}
        deadline = time.monotonic() + 10
        pixels = {}
        while pixels != expected and time.monotonic() < deadline:
            subprocess.run(['import', '-window', window, folder + '/window.png'], env=env,
                           check=True)
            pixels = {at: subprocess.check_output(
                ['convert', folder + '/window.png', '-crop', '1x1+' + at, '-depth', '8',
                 'rgb:-']).hex() for at in expected}
        assert pixels == expected, pixels
    finally:
        app.kill()
        app.wait()
print('sticky window: passed')
