"""Run under a private display. AppRegistry must observe both axes of a resize."""
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile
from time import monotonic, sleep

ROOT = Path(__file__).resolve().parents[2]


def verify(app, log, size, timeout=6):
    deadline = monotonic() + timeout
    while monotonic() < deadline and app.poll() is None:
        lines = log.read_text().splitlines()
        if lines and lines[-1] == 'render ' + size:
            return
        sleep(0.05)
    raise AssertionError((size, app.poll(), log.read_text()))


if len(sys.argv) == 1:
    env = {key: value for key, value in os.environ.items() if key not in (
        'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    sp.run([ROOT / 'tools/private-display', '-s', '-screen 0 1280x1024x24',
            sys.executable, __file__, 'inside'], cwd=ROOT, env=env, check=True)
    sys.exit(0)

with tempfile.TemporaryDirectory() as directory:
    log = Path(directory) / 'renders'
    image = Path(directory) / 'viewport.zx'
    sp.run(['build/ziran-compile', 'build', 'tests/ui/react_viewport.tsx', '-o', image],
           cwd=ROOT, check=True, timeout=120)
    with log.open('w') as stream:
        app = sp.Popen(['stdbuf', '-oL', 'build/ziran-compile', 'run', image],
                       cwd=ROOT, stdout=stream)
        try:
            # The first launch can also build the host providers for this image.
            verify(app, log, '640x360', timeout=120)
            window = sp.check_output(['timeout', '5', 'xdotool', 'search', '--sync',
                                      '--onlyvisible', '--name', '^Surface$'], text=True).strip()
            for size in ('412x360', '412x850', '640x360'):
                sp.run(['xdotool', 'windowsize', window, *size.split('x')], check=True)
                verify(app, log, size)
            print('PASS', log.read_text().strip())
        finally:
            app.terminate()
            app.wait(timeout=5)
