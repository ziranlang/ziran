#!/usr/bin/env python3
"""Check script timers in the window runner and in a native application."""
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import threading

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'tests/window-timers/main.tsx'
EXPECTED = ['microtask', 'interval', 'frame', 'timeout last']
ZIRAN = ['sh', str(ROOT / 'tools/native-env'), str(ROOT / 'build/ziran-compile')]

env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', LIBGL_ALWAYS_SOFTWARE='1',
           ZIRAN_ROOT=str(ROOT))
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)


def check(label, command):
    app = subprocess.Popen(
        ['dbus-run-session', '--', ROOT / 'tools/private-display', 'stdbuf', '-oL', *command],
        cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
        text=True, start_new_session=True)
    limit = threading.Timer(20, os.killpg, (app.pid, signal.SIGTERM))
    limit.start()
    lines = []
    try:
        for line in app.stdout:
            lines.append(line.strip())
            if len(lines) == len(EXPECTED):
                break
    finally:
        limit.cancel()
        try:
            os.killpg(app.pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
        app.wait(timeout=10)
    assert lines == EXPECTED, f'{label}: {lines}'
    print(f'{label}: timers fire')


with tempfile.TemporaryDirectory(prefix='window-timers-') as scratch:
    check('runner', [*ZIRAN, 'run', str(SOURCE)])
    native = Path(scratch) / 'timers'
    subprocess.run([*ZIRAN, 'build', str(SOURCE), '--target', 'native', '-o', str(native)],
                   cwd=ROOT, env=env, check=True, stdout=subprocess.DEVNULL)
    check('native', [str(native)])
