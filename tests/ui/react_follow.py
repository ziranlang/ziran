"""A React Native list moves to a field that gets the focus, unless scrollsChildToFocus
is false."""
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile
from time import monotonic, sleep

ROOT = Path(__file__).resolve().parents[2]


def inside(image):
    app = sp.Popen(['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run', image],
                   stdout=sp.PIPE, bufsize=0)
    os.set_blocking(app.stdout.fileno(), False)
    try:
        text, end = '', monotonic() + 60
        while monotonic() < end and text.count('focus') < 2:
            text += (app.stdout.read() or b'').decode()
            sleep(0.1)
        sleep(1)
        text += (app.stdout.read() or b'').decode()
        told = text.split()
        assert told.count('focus') == 2 and 'follows' in told and 'rests' not in told, told
    finally:
        app.terminate()
        app.wait(timeout=5)


if len(sys.argv) > 1:
    inside(sys.argv[1])
    sys.exit()
env = {key: value for key, value in os.environ.items() if key not in (
    'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
with tempfile.TemporaryDirectory(prefix='ziran-react-follow-') as directory:
    image = Path(directory) / 'follow.zx'
    sp.run([ROOT / 'build/ziran-compile', 'build', 'modules/react/tests/follow.tsx',
            '-o', image], cwd=ROOT, env=env, check=True)
    sp.run([ROOT / 'tools/private-display', '-s', '-screen 0 200x100x24',
            sys.executable, __file__, image], cwd=ROOT, env=env, check=True, timeout=240)
print('PASS lists that follow the focus or rest')
