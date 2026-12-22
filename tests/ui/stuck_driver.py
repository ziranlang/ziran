#!/usr/bin/env python3
"""A program that exits while its graphics driver hangs ends, and keeps what it stored."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'tests/ui/stuck_driver/main.tsx'
# The program allows the driver two seconds.
LIMIT = 10
DRIVER = '''#include <unistd.h>
unsigned eglInitialize(void *display, int *major, int *minor) {
  (void)display, (void)major, (void)minor;
  (void)!write(2, "stuck", 5);
  for (;;) pause();
}
'''


def private():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XMODIFIERS='@im=none', HARMONY_DESKTOP_RECOVERY='0')
    compiler = str(ROOT / 'build/ziran-compile')
    with tempfile.TemporaryDirectory(prefix='stuck-driver-') as temp:
        folder = Path(temp)
        (folder / 'driver.c').write_text(DRIVER)
        subprocess.run(['cc', '-shared', '-fPIC', '-o', folder / 'driver.so', folder / 'driver.c'], check=True)
        subprocess.run([compiler, 'build', SOURCE, '--target', 'native', '-o', folder / 'app'],
                       cwd=ROOT, env=env, check=True)
        for name, command in (('interpreted', [compiler, 'run', SOURCE]),
                              ('native', [folder / 'app'])):
            data = dict(env, XDG_DATA_HOME=str(folder / name))
            subprocess.run(command, env=dict(data, READ='1'), capture_output=True, timeout=120)
            start = time.time()
            stuck = subprocess.run(command, env=dict(data, LD_PRELOAD=str(folder / 'driver.so')),
                                   capture_output=True, text=True, timeout=60)
            seconds = time.time() - start
            assert stuck.returncode == 3 and 'stuck' in stuck.stderr, (name, stuck)
            assert seconds < LIMIT, (name, seconds)
            read = subprocess.run(command, env=dict(data, READ='1'), capture_output=True, text=True, timeout=60)
            assert (read.returncode, read.stdout) == (3, 'kept\n'), (name, read)
            print(f'{name}: ended after {seconds:.1f} s and kept its data')
    print('PASS exit with a stuck graphics driver')


if __name__ == '__main__':
    if len(sys.argv) > 1:
        private()
    else:
        hidden = ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')
        subprocess.run([ROOT / 'tools/private-display', sys.executable, __file__, '--private'], check=True,
                       env={k: v for k, v in os.environ.items() if k not in hidden})
