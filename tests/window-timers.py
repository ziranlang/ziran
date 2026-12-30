#!/usr/bin/env python3
"""Check script timers in the window runner and in a native application."""
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import threading

ROOT = Path(__file__).resolve().parents[1]
PROGRAMS = {
    'main.tsx': ['microtask', 'interval', 'frame', 'timeout last'],
    # Nothing else in these brings the timers or an HTML document.
    'timer.tsx': ['timer'],
    'clock.tsx': ['clock runs'],
    'frames.tsx': ['first true', 'job', 'second', 'third', 'next', 'TypeError'],
}
ZIRAN = ['sh', str(ROOT / 'tools/native-env'), str(ROOT / 'build/ziran-compile')]

env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', NO_AT_BRIDGE='1', GTK_A11Y='none', LIBGL_ALWAYS_SOFTWARE='1',
           ZIRAN_ROOT=str(ROOT))
for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
    env.pop(key, None)


def check(label, command, expected):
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
            if len(lines) == len(expected):
                break
    finally:
        limit.cancel()
        try:
            os.killpg(app.pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
        app.wait(timeout=10)
    assert lines == expected, f'{label}: {lines}'
    print(f'{label}: timers fire')


with tempfile.TemporaryDirectory(prefix='window-timers-') as scratch:
    for name, expected in PROGRAMS.items():
        source = ROOT / 'tests/window-timers' / name
        check(f'{name} in the runner', [*ZIRAN, 'run', str(source)], expected)
        native = Path(scratch) / source.stem
        subprocess.run([*ZIRAN, 'build', str(source), '--target', 'native', '-o', str(native)],
                       cwd=ROOT, env=env, check=True, stdout=subprocess.DEVNULL)
        check(f'{name} as a native program', [str(native)], expected)
