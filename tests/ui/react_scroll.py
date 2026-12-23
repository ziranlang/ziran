"""React Native scroll commands move scroll views and lists on both axes.

The program scrolls itself from timers and effects and prints where it ends up: twenty
rows of 24 pixels in a view of 100, 500 pixels in a view of 300, and fifty columns of 60.
A scroll view starts at the top again when it is mounted anew, and only then.
"""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
# After each step: the tall view, then the wide one.
WANTED = """start: 0 0 | 0 0
tall at 130
to: 0 130 | 0 0
tall at 90
twice: 0 90 | 0 0
tall at 380
end: 0 380 | 0 0
past: 0 380 | 0 0
tall at 0
top: 0 0 | 0 0
tall at 439
grown: 0 439 | 0 0
wide to: 0 439 | 70 0
wide end: 0 439 | 200 0
list at 1200
list: 0 439 | 200 0
list at 2700
list end: 0 439 | 200 0
done
"""
MOUNTED = """moved: 10 20 30 40
redrawn: 10 20 30 40
another above: 10 20 30 40
new key: 0 20 30 40
other component: 0 0 30 40
done
"""

env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
for program, wanted in (('scrolling', WANTED), ('remount', MOUNTED)):
    window = subprocess.Popen(
        [ROOT / 'tools/private-display', 'timeout', '120', 'stdbuf', '-oL',
         ROOT / 'build/ziran-compile', 'run', f'modules/react/tests/{program}.tsx'],
        cwd=ROOT, env=env, text=True, stdout=subprocess.PIPE)
    found = ''
    for line in window.stdout:
        found += line
        if line == 'done\n':
            break
    window.terminate()
    window.wait(20)
    assert found == wanted, found
print('PASS scroll commands: both axes, twice in a row, past the end and from an effect; '
      'a new start for a new scroll view')
