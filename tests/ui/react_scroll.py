"""React Native scroll commands move scroll views and lists on both axes.

The program scrolls itself from timers and effects and prints where it ends up: twenty
rows of 24 pixels in a view of 100, 500 pixels in a view of 300, and fifty columns of 60.
A scroll view starts at the top again when it is mounted anew, and only then.
"""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
# After each step: the tall view, the wide one and the list, then how the tall one came
# there and what it told. Speeds are whole display pixels a millisecond, as on Android.
WANTED = """start: 0 0 | 0 0 | 0 still
to: 0 130 | 0 0 | 0 at once
twice: 0 90 | 0 0 | 0 gradual glide 0 rest glide 0 rest
end: 0 380 | 0 0 | 0 gradual glide 1 rest
turned: 0 180 | 0 0 | 0 gradual glide -1 rest glide 0 rest
same place: 0 180 | 0 0 | 0 still
past: 0 380 | 0 0 | 0 at once glide 399 rest
top: 0 0 | 0 0 | 0 gradual glide -1 rest
grown: 0 439 | 0 0 | 0 gradual glide 2 rest
wide to: 0 439 | 70 0 | 0 still
wide end: 0 439 | 200 0 | 0 still
list: 0 439 | 200 0 | 1200 still
list end: 0 439 | 200 0 | 2700 still
done
"""
MOUNTED = """moved: 10 20 30 40
redrawn: 10 20 30 40
another above: 10 20 30 40
new key: 0 20 30 40
other component: 0 0 30 40
done
"""
TALL = """1000: 1000 of 15000000 | 1000 of 120000 shown
32700: 32700 of 15000000 | 32700 of 120000 shown
32800: 32800 of 15000000 | 32800 of 120000 shown
7500000: 7500000 of 15000000 | 119700 of 120000 shown
99999999: 14999700 of 15000000 | 119700 of 120000 shown
7500000: 7500000 of 15000000 | 119700 of 120000 shown
0: 0 of 15000000 | 0 of 120000 shown
done
"""

env = {key: value for key, value in os.environ.items()
       if key not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
for program, wanted in (('scrolling', WANTED), ('remount', MOUNTED), ('tall-list', TALL)):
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
      'a new start for a new scroll view; 100,000 rows')
