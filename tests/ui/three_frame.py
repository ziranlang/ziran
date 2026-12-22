"""Verify scene-only frames on a private display, including forced guest GC.

Run through the managed desktop runner under the shared benchmark lock.
"""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
env.update(HARMONY_DESKTOP_RECOVERY='0', MAKEFLAGS='-j1', JOBS='1',
           XMODIFIERS='@im=none', LC_ALL='C.UTF-8')

subprocess.run(['make', '-j1', '-s', 'build/ziran-compile'], cwd=root, env=env, check=True)
subprocess.run(['make', '-j1', '-s', '-f', 'tests/ui/three_frame.mk',
                '/tmp/ziran-three-frame-native'], cwd=root, env=env, check=True)
with tempfile.TemporaryDirectory(prefix='ziran-three-frame-') as directory:
    image = Path(directory) / 'three.zx'
    subprocess.run([str(root / 'build/ziran-compile'), 'build',
                    'tests/ui/three_frame.tsx', '-o', str(image)],
                   cwd=root, env=env, check=True)
    subprocess.run([root / 'tools/private-display', '/tmp/ziran-three-frame-native', str(image)],
                   cwd=root, env=env, check=True, timeout=120)
    example = Path(directory) / 'example.zx'
    subprocess.run([str(root / 'build/ziran-compile'), 'encode',
                    'examples/three/main.tsx', '--sdk-from', '.', '-o', str(example)],
                   cwd=root, env=env, check=True)
    subprocess.run([root / 'tools/private-display', '/tmp/ziran-three-frame-native', str(example),
                    'example'], cwd=root, env=env, check=True, timeout=120)
