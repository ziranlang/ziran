"""A list draws the rows again that React Native draws again, and no others.

tests/android/rows_again.tsx changes one thing per step: nothing, a new array with the
same items, a new renderItem, two items more, extraData. "i" is a call of renderItem and
"R" a draw of the row's memo component.
"""
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
# Printed by React Native 0.88.1 with this page on a Moto e6 play.
STOCK = '''step 0: i0 R0 i1 R1 i2 R2 i3 R3 i4 R4
step 1:
step 2: i0 i1 i2 i3 i4
step 3: i0 i1 i2 i3 i4
step 4: i0 i1 i2 i3 i4 i5 R5 i6 R6
step 5: i0 i1 i2 i3 i4 i5 i6
ready'''.splitlines()

env = {key: value for key, value in os.environ.items() if key not in (
    'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
page = subprocess.Popen(
    [ROOT / 'tools/private-display', '-s', '-screen 0 411x800x24', 'timeout', '40', 'stdbuf',
     '-oL', ROOT / 'build/ziran-compile', 'run', 'tests/android/rows_again.tsx'],
    cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
    start_new_session=True)
found = []
for line in page.stdout:
    found.append(line.rstrip())
    if found[-1] == 'ready':
        break
os.killpg(page.pid, 15)
page.wait(20)
if found != STOCK:
    sys.exit(f'AssertionError: {found}')
print('PASS a list draws the same rows again as React Native')
