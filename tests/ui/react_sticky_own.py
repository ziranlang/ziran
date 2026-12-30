"""A program draws the sticky headers of a scroll view and of a list itself.

As in React Native, each header learns its place, where the next one starts and how far
the view has moved.
"""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
PLACED = """  head 0: at 0
  head 0: next at 120
  head 1: at 120
moved
  head 0: scrolled to 30
  head 1: scrolled to 30
"""
WANTED = 'view\n' + PLACED + 'list\n' + PLACED + 'done\n'

env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
window = subprocess.Popen(
    [ROOT / 'tools/private-display', 'timeout', '60', 'stdbuf', '-oL',
     ROOT / 'build/ziran-compile', 'run', 'modules/react/tests/sticky-own.tsx'],
    cwd=ROOT, env=env, text=True, stdout=subprocess.PIPE)
found = ''
for line in window.stdout:
    found += line
    if line == 'done\n':
        break
window.terminate()
window.wait(20)
assert found == WANTED, found
print('PASS own sticky headers: places, the next header and the scroll position, in a '
      'scroll view and a list')
