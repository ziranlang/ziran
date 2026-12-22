"""Run one window-state program under an isolated X11 window manager."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def drive(program):
    with subprocess.Popen(['xfwm4', '--compositor=off', '--sm-client-disable'],
                          stdout=sys.stderr) as manager:
        try:
            for _ in range(200):
                if manager.poll() is not None:
                    raise RuntimeError('Private window manager exited')
                state = subprocess.check_output(['xprop', '-root', '_NET_SUPPORTING_WM_CHECK'])
                if b'window id #' in state:
                    return subprocess.call(program, timeout=60)
                time.sleep(0.025)
            raise RuntimeError('Private window manager did not start')
        finally:
            if manager.poll() is None:
                manager.terminate()
                try:
                    manager.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    manager.kill()


if __name__ == '__main__':
    if os.environ.get('DISPLAY'):
        raise SystemExit('Start without a desktop display')
    with tempfile.TemporaryDirectory() as temp:
        env = dict(os.environ, HARMONY_DESKTOP_RECOVERY='0', HOME=temp,
                   XDG_CONFIG_HOME=temp, XDG_CACHE_HOME=temp, XDG_RUNTIME_DIR=temp,
                   NO_AT_BRIDGE='1', GIO_USE_VFS='local', LC_ALL='C')
        for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS', 'SESSION_MANAGER'):
            env.pop(key, None)
        sys.exit(subprocess.call([Path(__file__).resolve().parents[3] / 'tools/private-display', '-s', '-screen 0 480x320x24',
            'dbus-run-session', '--', sys.executable, '-c',
            'import runpy, sys; sys.exit(runpy.run_path(sys.argv[1])["drive"](sys.argv[2:]))',
            str(Path(__file__).resolve()), *sys.argv[1:]], env=env))
