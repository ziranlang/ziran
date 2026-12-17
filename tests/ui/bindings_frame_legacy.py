"""Headless native image/text frame contracts; run under bench.lock."""
import os
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parents[2]
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
env.update(HARMONY_DESKTOP_RECOVERY='0', MAKEFLAGS='-j1', JOBS='1')
subprocess.run(['make', '-s', '-j1', '-f', 'tests/ui/bindings_frame_legacy.mk',
                '/tmp/ziran-bindings-frame-legacy'], cwd=root, env=env, check=True)
with tempfile.TemporaryDirectory(prefix='ziran-bindings-legacy-') as directory:
    image = Path(directory) / 'legacy.zx'
    subprocess.run([str(root / 'build/ziran-compile'), 'build',
                    'tests/ui/bindings_frame_legacy.tsx', '-o', str(image)],
                   cwd=root, env=env, check=True)
    subprocess.run(['/tmp/ziran-bindings-frame-legacy', str(image)],
                   cwd=root, env=env, check=True, timeout=120)
