#!/usr/bin/env python3
"""Check queued native window updates using a private Xvfb display."""
import os
from pathlib import Path
import shlex
import subprocess
import select
import resource

root = Path(__file__).resolve().parents[1]
resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
output = root / 'build/x11-window-resize'
output.parent.mkdir(exist_ok=True)
flags = shlex.split(subprocess.check_output(
    ['pkg-config', '--cflags', '--libs', 'x11', 'xrandr', 'glib-2.0', 'pangocairo'], text=True))
subprocess.run(['cc', '-std=gnu11', '-O2', '-Wall', '-Wextra', '-Isrc',
                '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections',
                'tests/x11-window-resize.c', '-o', str(output), *flags, '-pthread', '-lm'],
               cwd=root, check=True)
env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0')
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)
read_fd, write_fd = os.pipe()
server = subprocess.Popen(['Xvfb', '-displayfd', str(write_fd), '-screen', '0', '1600x1000x24',
                           '-nolisten', 'tcp'], env=env, pass_fds=(write_fd,))
os.close(write_fd)
try:
    with os.fdopen(read_fd) as display:
        assert select.select([display], [], [], 10)[0], 'Private display did not start'
        env['DISPLAY'] = ':' + display.readline().strip()
    subprocess.run([str(output)], cwd=root, env=env, check=True, timeout=15)
finally:
    server.terminate()
    server.wait(timeout=10)
