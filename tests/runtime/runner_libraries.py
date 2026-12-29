#!/usr/bin/env python3
"""Load each zx-*.so of the Linux runner and resolve every name it uses.

The runner opens these libraries only when a program needs them, so a library that
was linked without one of its packages would otherwise fail on somebody's desktop.
Run after `make runner`.
"""
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get('BUILD_DIR', ROOT / 'build')).resolve()
libraries = sorted(BUILD.glob('zx-*.so'))
assert libraries, f'no runner libraries in {BUILD}'
failed = 0
for library in libraries:
    # The runner loads the view first for libraries that call it.
    calls_view = library.name != 'zx-view.so' and any(
        name in library.read_bytes() for name in (b'zx_ui_', b'platform_window_'))
    before = [BUILD / 'zx-view.so'] if calls_view else []
    result = subprocess.run(
        [BUILD / 'ziran-run', '--help'], capture_output=True, text=True,
        env={**os.environ, 'LD_BIND_NOW': '1',
             'LD_PRELOAD': ':'.join(map(str, [*before, library]))})
    problem = next((line for line in result.stderr.splitlines()
                    if 'symbol' in line or 'ld.so' in line), '')
    failed += bool(problem)
    print('FAIL' if problem else 'ok  ', library.name, problem)
sys.exit(f'{failed} libraries do not load' if failed else 0)
