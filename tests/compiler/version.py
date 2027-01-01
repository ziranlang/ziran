#!/usr/bin/env python3
"""`ziran --version` prints the version of the SDK, through the launcher and the compiler."""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]
expected = f"ziran {(ROOT / 'VERSION').read_text().strip()}\n"
env = {name: value for name, value in os.environ.items() if name != 'ZIRAN_ROOT'}
for command in (ROOT / 'ziran', ROOT / 'build/ziran-compile'):
    answer = subprocess.run([command, '--version'], cwd='/', env=env, text=True,
                            capture_output=True, check=True).stdout
    if answer != expected:
        raise SystemExit(f'{command}: expected {expected!r}, got {answer!r}')
print(f'PASS {expected.strip()}')
