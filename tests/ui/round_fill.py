"""Check GPU-drawn round fills pixel by pixel on a private display.

Each pixel well inside a shape has its fill, each pixel well outside has the
ground behind it, and edge pixels lie between the two.
"""
import argparse
import math
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--keep', type=Path, help='also write the captured pixels here')
args = p.parse_args()
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
env.update(HARMONY_DESKTOP_RECOVERY='0', MAKEFLAGS='-j1', JOBS='1',
           XMODIFIERS='@im=none', LC_ALL='C.UTF-8')
teal, mint = (0, 121, 107), (128, 203, 196)
light, dark = (250, 250, 250), (18, 18, 18)
half = tuple(round(a * 0.5 + b * 0.5) for a, b in zip(teal, light))
# x, y, width, height, corner radius, fill, ground
shapes = [(10, 10, 64, 64, 32, teal, light), (90, 10, 182, 182, 91, teal, light),
          (290, 10, 241, 241, 120.5, teal, light), (10, 270, 64, 64, 32, mint, dark),
          (90, 270, 182, 182, 91, mint, dark), (290, 270, 241, 241, 120.5, mint, dark),
          (550, 10, 80, 80, 40, half, light), (545, 110, 90, 30, 15, teal, light),
          (545, 160, 90, 60, 12, teal, light)]
with tempfile.TemporaryDirectory(prefix='ziran-round-fill-') as directory:
    runner = Path(directory) / 'round-fill-native'
    subprocess.run(['make', '-j1', '-s', 'build/ziran-compile'], cwd=root, env=env, check=True)
    subprocess.run(['make', '-j1', '-s', '-f', 'tests/ui/round_fill.mk',
                    f'ROUND_FILL_NATIVE={runner}', str(runner)], cwd=root, env=env, check=True)
    image = Path(directory) / 'round.zx'
    subprocess.run([str(root / 'build/ziran-compile'), 'build', 'tests/ui/round_fill.tsx',
                    '-o', str(image)], cwd=root, env=env, check=True)
    captured = args.keep or Path(directory) / 'round.ppm'
    subprocess.run([root / 'tools/private-display', str(runner), str(image), str(captured)],
                   cwd=root, env=env, check=True, timeout=120)
    data = Path(captured).read_bytes()
_, size, _, pixels = data.split(b'\n', 3)
width, height = map(int, size.split())
assert (width, height) == (640, 520), (width, height)
for x, y, w, h, r, fill, ground in shapes:
    edge = 0
    for py in range(y - 2, y + h + 2):
        for px in range(x - 2, x + w + 2):
            qx = abs(px + 0.5 - x - w / 2) - w / 2 + r
            qy = abs(py + 0.5 - y - h / 2) - h / 2 + r
            distance = math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) - r
            at = (py * width + px) * 3
            found = pixels[at:at + 3]
            if distance <= -1:
                assert all(abs(a - b) <= 1 for a, b in zip(found, fill)), (x, y, px, py, tuple(found), fill)
            elif distance >= 1:
                assert all(abs(a - b) <= 1 for a, b in zip(found, ground)), (x, y, px, py, tuple(found), ground)
            else:
                assert all(min(a, b) - 1 <= v <= max(a, b) + 1
                           for v, a, b in zip(found, fill, ground)), (x, y, px, py, tuple(found))
                edge += all(2 < abs(v - a) and 2 < abs(v - b)
                            for v, a, b in zip(found, fill, ground) if abs(a - b) > 8)
    assert edge, ('edges are not antialiased', x, y)
print('round fills: %d shapes match on light and dark ground' % len(shapes))
