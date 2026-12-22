#!/usr/bin/env python3
"""viewport(), bounds() and focus() on the web, in TSX and Lua: while the program
starts, after the view opens, after a resize and after scrolling. A third program
checks CSS media queries, the window size and dropped files, a fourth frame
handlers in a hidden tab, a fifth the events of input, a sixth what frame
handlers update, a seventh 3D textures, an eighth types while the memory grows. Then
pictures the program loads, scrolling by program, long lists and a coroutine
program without a view."""

import os
import shutil
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def check(program, directory):
    compiler = os.environ.get('ZIRAN_COMPILER', ROOT / 'build/ziran-compile')
    environment = {**os.environ, 'ZIRAN_ROOT': str(ROOT),
                   'CHROMIUM': os.environ.get('CHROMIUM') or shutil.which('chromium')}
    source = ROOT / 'tests/zx-image' / program
    page = source.parent.name.replace('-', '_') + '.mjs'
    if source.parent.name == 'view-browser':
        # A project with a service of its own, which update writes a lock for.
        project = directory / 'project'
        shutil.copytree(source.parent, project)
        subprocess.run([str(compiler), 'update'], cwd=project, check=True, timeout=120,
                       env=environment, stdout=subprocess.DEVNULL)
        source = project / source.name
    output = directory / program
    subprocess.run([str(compiler), 'build', str(source), '--target', 'web', '-o',
                    str(output / 'index')],
                   check=True, stdout=subprocess.DEVNULL, timeout=600, env=environment)
    subprocess.run(['node', ROOT / 'tests/zx-image' / page, output],
                   check=True, timeout=300, env=environment)


def main():
    programs = ['view-hosts/main.tsx', 'view-hosts/main.lua', 'view-browser/main.tsx',
                'view-background/main.tsx', 'view-events/main.tsx', 'view-frames/main.tsx',
                'view-three/main.tsx', 'view-growth/main.tsx',
                'view-pictures/main.tsx', 'view-scroll/main.tsx',
                'view-long/main.tsx', 'view-coroutine/main.lua',
                'view-storage/main.tsx']
    with tempfile.TemporaryDirectory() as scratch, ThreadPoolExecutor(2) as pool:
        for job in [pool.submit(check, name, Path(scratch)) for name in programs]:
            job.result()
    print(f'PASS view hosts in Chromium: {", ".join(programs)}')


if __name__ == '__main__':
    main()
