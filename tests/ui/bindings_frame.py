"""Headless real Material progress versus full rebuild, run under bench.lock."""
import os
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
env.update(HARMONY_DESKTOP_RECOVERY='0', MAKEFLAGS='-j1', JOBS='1', ZIRAN_ROOT=str(root))
subprocess.run(['make', '-s', '-j1', 'build/ziran-compile'], cwd=root, env=env, check=True)
with tempfile.TemporaryDirectory(prefix='ziran-bindings-frame-') as directory:
    runner = Path(directory) / 'bindings-native'
    subprocess.run(['make', '-s', '-j1', '-f', 'tests/ui/bindings_frame.mk',
                    f'BINDINGS_FRAME_NATIVE={runner}', str(runner)],
                   cwd=root, env=env, check=True)
    image = Path(directory) / 'bindings.zx'
    subprocess.run([str(root / 'build/ziran-compile'), 'build',
                    'tests/ui/bindings_frame.tsx', '-o', str(image)],
                   cwd=root, env=env, check=True)
    def digest(path):
        with Path(path).open('rb') as file:
            return hashlib.file_digest(file, 'sha256').hexdigest()
    print(json.dumps({
        'compiler_sha256': digest(root / 'build/ziran-compile'),
        'runner_sha256': digest(runner),
        'image_sha256': digest(image),
    }, sort_keys=True), flush=True)
    reference = Path(directory) / 'reference.bin'
    for mode in ('record', 'compare'):
        subprocess.run([str(runner), str(image), str(reference), mode],
                       cwd=root, env=env, check=True, timeout=120)
    carousel = Path(directory) / 'carousel.zx'
    subprocess.run([str(root / 'build/ziran-compile'), 'build',
                    'tests/ui/carousel_refresh.tsx', '-o', str(carousel)],
                   cwd=root, env=env, check=True)
    subprocess.run([str(runner), str(carousel), str(reference), 'carousel'],
                   cwd=root, env=env, check=True, timeout=120)
