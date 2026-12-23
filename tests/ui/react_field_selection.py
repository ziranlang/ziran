"""What a TextInput of React Native selects: selectTextOnFocus, selection, and the
setSelection, clear and isFocused of its ref. The page is tests/android/field-selection.tsx."""
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
FIRST, SECOND, THIRD, FOURTH = 20, 60, 100, 140
# A press at a height or a typed letter, and the lines that the page prints then.
STEPS = [(FIRST, ['all 0 5']), ('x', ['all 1 1']), (SECOND, ['asked 3 3']),
         (FIRST, ['all 0 1']),
         (THIRD, ['held 1 3']), (FOURTH, []),
         ('s', ['asked 2 4']), ('y', ['text abyef', 'asked 3 3']),
         (FOURTH, []), ('c', ['focused false']), (SECOND, ['asked 0 0']),
         ('z', ['text z', 'asked 1 1']),
         (FOURTH, []), ('h', []), (THIRD, ['held 4 4'])]


def inside():
    page = subprocess.Popen(
        ['timeout', '60', 'stdbuf', '-oL', ROOT / 'build/ziran-compile', 'run',
         'tests/android/field-selection.tsx'], cwd=ROOT, stdout=subprocess.PIPE)
    assert page.stdout.readline() == b'ready\n'
    os.set_blocking(page.stdout.fileno(), False)
    for step, wanted in STEPS:
        if isinstance(step, int):
            subprocess.run(['xdotool', 'mousemove', '30', str(step), 'click', '1'], check=True)
        else:
            subprocess.run(['xdotool', 'type', step], check=True)
        subprocess.run(['sleep', '0.5'], check=True)
        found = (page.stdout.read() or b'').decode().splitlines()
        assert found == wanted, (step, found, wanted)
    page.terminate()
    page.wait(20)
    print('PASS the selection of fields')


if __name__ == '__main__':
    if '--inside' in sys.argv:
        inside()
    else:
        env = {key: value for key, value in os.environ.items() if key not in (
            'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
        env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'tools/private-display', '-s', '-screen 0 411x800x24',
                        sys.executable, __file__, '--inside'], cwd=ROOT, env=env, check=True)
