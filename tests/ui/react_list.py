"""A React Native list builds and measures only the rows around its viewport.

Rows of 40, 50 and 60 pixels in a list of 600, with one viewport of rows before and after
it. The wanted rows follow from React Native's VirtualizeUtils and ViewabilityHelper.
"""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
# The first rows stay. A jump reports its rows as gone before the new ones are drawn.
WANTED = """start: rows 0-23
failed 40 23 50
beyond: rows 0-23
seen 12-23 changed 24
down: rows 0-35
seen 24-35 changed 24
further: rows 0-4,11-47
seen 32-43 changed 16
end 200
near the end: rows 0-4,20-47
seen 34-45 changed 4
index: rows 0-4,21-47
seen  changed 12
seen 0-11 changed 12
back: rows 0-23
separators: rows 0-23
lit r1 r2
done
"""

env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
window = subprocess.Popen(
    [ROOT / 'tools/private-display', 'timeout', '120', 'stdbuf', '-oL',
     ROOT / 'build/ziran-compile', 'run', 'modules/react/tests/windowed.tsx'],
    cwd=ROOT, env=env, text=True, stdout=subprocess.PIPE)
found = ''
for line in window.stdout:
    found += line
    if line == 'done\n':
        break
window.terminate()
window.wait(20)
# How many batches the first rows take depends on the time each takes.
before, _, after = found.partition('start: ')
assert before.startswith('start 0\n') and 'seen 0-11 ' in before, found
assert 'start: ' + after == WANTED, found
print('PASS list: rows around the viewport, seen rows, edges, separators and commands')
