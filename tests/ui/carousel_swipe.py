"""Time real carousel swipe releases on a headless tree, the first one and the
later ones apart; needs no display. Run: python3 tests/ui/carousel_swipe.py
"""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
env.update(HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none', LC_ALL='C.UTF-8',
           ZIRAN_ROOT=str(root))
subprocess.run(['make', '-s', '-j1', 'build/ziran-compile'], cwd=root, env=env, check=True)
with tempfile.TemporaryDirectory(prefix='ziran-carousel-swipe-') as directory:
    native = Path(directory) / 'carousel-swipe-native'
    subprocess.run(['make', '-s', '-j1', '-f', 'tests/ui/carousel_swipe.mk',
                    f'CAROUSEL_SWIPE_NATIVE={native}', str(native)],
                   cwd=root, env=env, check=True)
    image = Path(directory) / 'carousel_swipe.zx'
    subprocess.run([str(root / 'build/ziran-compile'), 'build', 'tests/ui/carousel_swipe.tsx',
                    '-o', str(image)], cwd=root, env=env, check=True,
                   capture_output=True, text=True)
    result = subprocess.run([str(root / 'tools/private-display'), str(native), str(image)],
                            cwd=root, env=env, capture_output=True, text=True, timeout=120)
    output = result.stdout + result.stderr
    assert result.returncode == 0, output
    print(output.strip())
