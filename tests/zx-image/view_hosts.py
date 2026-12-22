#!/usr/bin/env python3
"""viewport(), bounds() and focus() on the web, in TSX and Lua: while the program
starts, after the view opens, after a resize and after scrolling."""

import os
import shutil
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def check(program, directory):
    compiler = os.environ.get('ZIRAN_COMPILER', ROOT / 'build/ziran-compile')
    subprocess.run([str(compiler), 'build', str(ROOT / 'tests/zx-image/view-hosts' / program),
                    '--target', 'web', '-o', str(directory / program / 'index')],
                   check=True, stdout=subprocess.DEVNULL, timeout=600,
                   env={**os.environ, 'ZIRAN_ROOT': str(ROOT)})
    subprocess.run(['node', ROOT / 'tests/zx-image/view_hosts.mjs', directory / program],
                   check=True, timeout=120,
                   env={**os.environ,
                        'CHROMIUM': os.environ.get('CHROMIUM') or shutil.which('chromium')})


def main():
    programs = ['main.tsx', 'main.lua']
    with tempfile.TemporaryDirectory() as scratch, ThreadPoolExecutor(2) as pool:
        for job in [pool.submit(check, name, Path(scratch)) for name in programs]:
            job.result()
    print(f'PASS view hosts in Chromium: {", ".join(programs)}')


if __name__ == '__main__':
    main()
