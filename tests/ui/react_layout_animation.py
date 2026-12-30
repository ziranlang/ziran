"""LayoutAnimation's `delay` holds a move back, and its end is told after `duration`."""
import os
from pathlib import Path
import subprocess as sp
import sys
import tempfile
from time import monotonic, sleep

ROOT = Path(__file__).resolve().parents[2]
WIDTH = 240


def left():
    """Where the red square starts, or -1."""
    data = sp.check_output(['import', '-window', 'root', '-crop', f'{WIDTH}x1+0+20',
                            '-depth', '8', 'rgb:-'])
    row = [tuple(data[at:at + 3]) for at in range(0, len(data), 3)]
    return row.index((255, 0, 0)) if (255, 0, 0) in row else -1


def inside():
    with tempfile.TemporaryDirectory() as directory:
        log = Path(directory) / 'log'
        with log.open('w') as stream:
            app = sp.Popen([ROOT / 'build/ziran-compile', 'run',
                            'modules/react/tests/layout-animation.tsx'], cwd=ROOT, stdout=stream)
        try:
            end = monotonic() + 120
            while left() != 0 and monotonic() < end and app.poll() is None:
                sleep(0.2)
            assert left() == 0, (app.poll(), 'the program does not show')
            sp.run(['xdotool', 'mousemove', '100', '60', 'click', '1'], check=True)
            start, places, told = monotonic(), [], None
            while monotonic() - start < 3.2:
                places.append((monotonic() - start, left()))
                if told is None and 'end' in log.read_text():
                    told = monotonic() - start
            assert all(at == 0 for time, at in places if time < 1.3), places
            moving = [at for _, at in places if 0 < at < 200]
            assert len(moving) > 2 and moving == sorted(moving), places
            assert places[-1][1] == 200, places
            assert log.read_text().split() == ['go', 'end'], log.read_text()
            assert told is not None and 0.9 < told < 1.5, told
        finally:
            app.terminate()
            app.wait(timeout=5)


if len(sys.argv) > 1:
    inside()
    sys.exit()
env = {key: value for key, value in os.environ.items() if key not in (
    'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
sp.run([ROOT / 'tools/private-display', '-s', f'-screen 0 {WIDTH}x120x24',
        sys.executable, __file__, '--inside'], cwd=ROOT, env=env, check=True, timeout=240)
print('PASS a delayed layout animation')
