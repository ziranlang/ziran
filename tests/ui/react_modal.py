"""A React Native Modal slides and fades in and out in one movement.

A white page opens a black dialog without an animation, sliding and fading. Pictures of
one column show how much of it is black, and how dark it is, while it moves.
"""
import os
from pathlib import Path
import subprocess
import sys
import threading
import time

ROOT = Path(__file__).resolve().parents[2]
STEPS = ['none opens', 'none closes', 'slide opens', 'slide closes', 'fade opens',
         'fade closes']


def darkness():
    pixels = subprocess.check_output(['import', '-window', 'root', '-crop', '1x600+200+0',
                                      '-depth', '8', 'gray:-'])
    return 255 - sum(pixels) / len(pixels)


def inside():
    app = subprocess.Popen(
        ['stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
         'modules/react/tests/modal.tsx'], cwd=ROOT, text=True, stdout=subprocess.PIPE)
    lines = []

    def read():
        for line in app.stdout:
            lines.append((time.monotonic(), line.strip()))

    threading.Thread(target=read, daemon=True).start()
    seen = []
    while app.poll() is None and not any(line.startswith('done') for _, line in lines):
        before = time.monotonic()
        seen.append((before, darkness(), time.monotonic()))
    app.terminate()
    app.wait(20)
    text = [line for _, line in lines]
    assert text[-1] == 'done 0', text
    assert [line for line in text if line.startswith('shown')] == \
        ['shown none', 'shown slide', 'shown fade'], text
    times = [(at, line) for at, line in lines if line in STEPS]
    moved = 0
    for i, (at, name) in enumerate(times):
        end = times[i + 1][0] if i + 1 < len(times) else at + 0.7
        # The first picture may still show the page before the step.
        dark = [value for start, value, taken in seen if start > at and taken < end]
        assert dark, name
        opens = name.endswith('opens')
        assert abs(dark[-1] - (255 if opens else 0)) < 1, (name, dark)
        while len(dark) > 1 and dark[0] == (0 if opens else 255):
            dark.pop(0)
        order = dark if opens else dark[::-1]
        assert order == sorted(order), (name, dark)
        middle = [value for value in dark if 2 < value < 253]
        moved += bool(middle)
        assert not (name.startswith('none') and middle), (name, dark)
    assert moved, 'no picture shows a movement'
    print('PASS Modal: opens and closes at once, sliding and fading, in one movement')


if '--inside' in sys.argv:
    inside()
else:
    env = {key: value for key, value in os.environ.items()
           if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                          'DBUS_SESSION_BUS_ADDRESS')}
    env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
    subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 400x600x24',
                    sys.executable, __file__, '--inside'], env=env, check=True, timeout=300)
