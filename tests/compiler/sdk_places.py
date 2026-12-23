#!/usr/bin/env python3
"""A library is one module wherever the SDK sits: behind a link or in the program's folder."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MODULES = ('bytes', 'javascript', 'json', 'lua', 'math', 'process', 'text', 'time')


def check(work, sdk):
    env = dict(os.environ, ZIRAN_ROOT=str(sdk))
    image = work / 'program.zx'
    for command in ([ROOT / 'build/ziran-compile', 'build', work / 'main.lua', '-o', image],
                    [ROOT / 'build/ziran-run', image]):
        done = subprocess.run([str(c) for c in command], env=env, text=True,
                              capture_output=True, timeout=120)
        assert not done.returncode, (sdk, done.stderr[-1500:])
    assert done.stdout == '2\t3\ta,b\n', (sdk, done.stdout)


def main():
    with tempfile.TemporaryDirectory(prefix='zx-sdk-places-') as folder:
        work = Path(folder).resolve()
        (work / 'main.lua').write_text(
            'local list = {"a", "b"}\nprint(#list, select("#", 1, 2, 3), table.concat(list, ","))\n')
        (work / 'linked').symlink_to(ROOT)
        check(work, work / 'linked')
        inside = work / 'sdk'
        for name in MODULES:
            shutil.copytree(ROOT / 'modules' / name, inside / 'modules' / name,
                            ignore=shutil.ignore_patterns('.git', 'tests', '__pycache__'))
        (inside / 'src').mkdir()
        (inside / 'src/compiler').symlink_to(ROOT / 'src/compiler')
        check(work, inside)
    print('PASS an SDK behind a link and in the folder of the program')


if __name__ == '__main__':
    main()
