"""Rows that get their place don't each search the list again for the rows that come next.
The page is tests/android/row_keys.tsx: 48 rows took 4853 keys that way, and take 989."""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
env = {key: value for key, value in os.environ.items() if key not in (
    'DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')}
env.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_ROOT=str(ROOT))
said = subprocess.run(
    [ROOT / 'tools/private-display', '-s', '-screen 0 411x800x24', 'bash', '-c',
     'timeout 60 stdbuf -oL build/ziran-compile run tests/android/row_keys.tsx | grep -m1 ^rows'],
    cwd=ROOT, env=env, stdout=subprocess.PIPE, check=True).stdout.decode().split()
assert said[0::2] == ['rows', 'keys'], said
rows, keys = int(said[1]), int(said[3])
assert 0 < rows < 100 and keys < 40 * rows, said
print(f'PASS {rows} rows asked for {keys} keys')
