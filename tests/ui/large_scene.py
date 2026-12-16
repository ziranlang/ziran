"""Run the full Studio terminal-sized scene on a private Xvfb display.

Build with ./ziran build tests/ui/large_scene.tsx -o /var/tmp/large-scene.zx,
then run python3 tests/ui/large_scene.py --image /var/tmp/large-scene.zx.
The runner defaults to build/ziran-ui (make -j1 build/ziran-ui).
"""
import argparse
import os
from pathlib import Path
import select
import subprocess
import tempfile
import time

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--runner', type=Path, default=Path('build/ziran-ui'))
p.add_argument('--image', type=Path, required=True)
a = p.parse_args()
env = dict(os.environ)
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
env['HARMONY_DESKTOP_RECOVERY'] = '0'
env['XMODIFIERS'] = '@im=none'
children = []
with tempfile.TemporaryDirectory(prefix='ziran-large-scene-') as directory:
    root = Path(directory)
    for key in ('XDG_CONFIG_HOME', 'XDG_DATA_HOME', 'XDG_CACHE_HOME'):
        env[key] = str(root / key)
    env['ZX_NAMESPACE_ROOT'] = directory
    try:
        x = subprocess.Popen(['Xvfb', '-displayfd', '1', '-screen', '0', '1280x820x24', '-nolisten', 'tcp'],
                             env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        children.append(x)
        assert select.select([x.stdout], [], [], 10)[0], 'Private Xvfb did not start'
        env['DISPLAY'] = ':' + x.stdout.readline().decode().strip()
        with (root / 'output').open('wb') as output:
            app = subprocess.Popen(['stdbuf', '-oL', str(a.runner.resolve()), str(a.image.resolve())], env=env, stdout=output, stderr=output)
            children.append(app)
            deadline = time.monotonic() + 90
            peak = 0
            while time.monotonic() < deadline:
                log = (root / 'output').read_text()
                assert app.poll() is None, f'Native scene exited {app.returncode}: {log}'
                status = Path(f'/proc/{app.pid}/status').read_text()
                for line in status.splitlines():
                    if line.startswith('VmHWM:'):
                        peak = max(peak, int(line.split()[1]))
                if 'retained rebuilds complete' in log:
                    print(log.strip())
                    print(f'Native process peak RSS: {peak} KiB')
                    break
                time.sleep(.1)
            else:
                raise AssertionError('Native scene rebuild timed out: ' + log)
    finally:
        for child in reversed(children):
            if child.poll() is None:
                child.terminate()
            try:
                child.wait(timeout=5)
            except subprocess.TimeoutExpired:
                child.kill()
                child.wait(timeout=5)
