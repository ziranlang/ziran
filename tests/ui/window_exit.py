#!/usr/bin/env python3
"""A program that exits while its window still opens keeps its status and output."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / 'tests/ui/window_exit/main.tsx'
RUNS = 40


def private():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XMODIFIERS='@im=none', HARMONY_DESKTOP_RECOVERY='0')
    compiler = str(ROOT / 'build/ziran-compile')
    with tempfile.TemporaryDirectory(prefix='window-exit-') as temp:
        program = str(Path(temp) / 'program')
        subprocess.run([compiler, 'build', SOURCE, '--target', 'native', '-o', program],
                       cwd=ROOT, env=env, check=True, stdout=subprocess.DEVNULL)
        for command in ([program], [compiler, 'run', str(SOURCE)]):
            for turn in range(RUNS):
                result = subprocess.run(command, cwd=ROOT, env=env, capture_output=True, timeout=60)
                assert (result.returncode, result.stdout) == (3, b'out\n'), (command, turn, result)
    print('PASS exits while the window opens')


if __name__ == '__main__':
    if len(sys.argv) > 1:
        private()
    else:
        hidden = ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS')
        subprocess.run([ROOT / 'tools/private-display', sys.executable, __file__, '--private'], check=True,
                       env={k: v for k, v in os.environ.items() if k not in hidden})
