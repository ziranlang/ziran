"""Build portable TSX consumers and verify them on a private native display.

Run python3 tests/ui/scroll_frame.py from the SDK checkout.
"""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'tests/ui/scroll_frame.tsx').read_text()
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
env.update(ZIRAN_ROOT=str(root), HARMONY_DESKTOP_RECOVERY='0', XMODIFIERS='@im=none', LC_ALL='C.UTF-8')
cases = [
    ('normal', source, None),
    ('nonfinite', source.replace('return { scrollY: time };',
                                'return { scrollY: time / (time - time) };'),
     'frame scrollY requires finite pixels on a scroll container'),
    ('nonnumeric', source.replace('return { scrollY: time };',
                                 'return { scrollY: "invalid" };'),
     'frame scrollY requires finite pixels on a scroll container'),
    ('not-container', source.replace('<main style="height:280px">',
                                    '<main style="height:280px" onFrame={() => ({scrollY:1})}>'),
     'frame scrollY requires finite pixels on a scroll container'),
    ('wheel-shape', source.replace('return { handled: true, changed: false };',
                                  'return { handled: true, changed: 0 };'),
     'wheel result requires boolean handled and changed'),
]
with tempfile.TemporaryDirectory(prefix='ziran-scroll-frame-') as directory:
    native = Path(directory) / 'scroll-frame-native'
    subprocess.run(['make', '-s', '-j1', '-f', 'tests/ui/scroll_frame.mk',
                    f'SCROLL_NATIVE={native}', str(native)], cwd=root, env=env, check=True)
    curves = Path(directory) / 'curves'
    subprocess.run(['tests/standalone-cc', '-Isrc', 'tests/ui/glide/curves.c', 'src/ui/glide.c', '-lm', '-o',
                    str(curves)], cwd=root, check=True)
    subprocess.run([str(curves), 'tests/ui/glide/curves.txt', 'tests/ui/glide/stretch.txt'], cwd=root, check=True)
    for name, content, error in cases:
        path = Path(directory) / (name + '.tsx')
        path.write_text(content)
        image = path.with_suffix('.zx')
        subprocess.run([str(root / 'build/ziran-compile'), 'build', str(path), '-o', str(image)],
                       cwd=root, env=env, check=True, capture_output=True, text=True)
        result = subprocess.run([root / 'tools/private-display', native, str(image)],
                                cwd=root, env=env, capture_output=True, text=True, timeout=30)
        output = result.stdout + result.stderr
        if error:
            assert result.returncode != 0 and error in output, (name, output)
        else:
            assert result.returncode == 0, output
            print(output.strip())
        print(name + ': passed')
    for mode in ('dialog', 'field', 'glide', 'stock', 'wheel', 'round', 'bars', 'groups',
                 'corners', 'sticky', 'sticky-round'):
        path = Path(directory) / (mode + '.tsx')
        test = mode.removesuffix('-round')
        content = (root / f'tests/ui/scroll_frame_{test}.tsx').read_text()
        if test != mode:
            content = content.replace('overflow-y:auto', 'overflow-y:auto;border-radius:24px')
        path.write_text(content)
        image = path.with_suffix('.zx')
        subprocess.run([str(root / 'build/ziran-compile'), 'build', str(path), '-o', str(image)],
                       cwd=root, env=env, check=True, capture_output=True, text=True)
        result = subprocess.run([root / 'tools/private-display', native, str(image),
                                 test], cwd=root, env=env, capture_output=True, text=True,
                                timeout=30)
        assert result.returncode == 0, result.stdout + result.stderr
        print((result.stdout + result.stderr).strip())
        print(mode + ': passed')
