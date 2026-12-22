#!/usr/bin/env python3
"""Show how long Windows builds of the same app take, and check what they compile again.

The first build fills an empty cache. An unchanged app and an app with another text must
then compile no C source, and must get the program that a build without a cache makes."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
WINE = os.name != 'nt'


def windows(value):
    text = Path(value).resolve().as_posix()
    return 'Z:' + text if WINE else text


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', required=True)
    parser.add_argument('--clang', required=True)
    parser.add_argument('--project', type=Path, default=ROOT / 'examples/windows-app',
                        help='a folder with main.tsx, which has the text "Click me"')
    options = parser.parse_args()
    cc, clang = (shutil.which(tool) or tool for tool in (options.cc, options.clang))
    with tempfile.TemporaryDirectory(prefix='ziran-time-', ignore_cleanup_errors=True) as folder:
        measure(Path(folder), options.project, windows(cc), windows(clang))


def measure(work, project, cc, clang):
    app = work / 'app'
    app.mkdir()
    for name in ('main.tsx', 'ziran.toml'):
        shutil.copy(project / name, app)
    source = (app / 'main.tsx').read_text('utf-8')
    assert 'Click me' in source

    def build(title, cache):
        (work / cache).mkdir(exist_ok=True)
        env = dict(os.environ, ZIRAN_ROOT=windows(ROOT), BUILD_DIR=windows(ROOT / 'build'),
                   ZIRAN_WINDOWS_CC=cc, ZIRAN_CLANG=clang, ZIRAN_BUILD_TIMINGS='1',
                   LOCALAPPDATA=windows(work / cache))
        if WINE:  # Wine sets LOCALAPPDATA itself, to a folder in its prefix.
            env['WINEPREFIX'] = str(work / cache)
            env.pop('DISPLAY', None)
        command = [*(['wine'] if WINE else []), windows(ROOT / 'build/ziran-compile.exe'),
                   'build', '.', '--target', 'windows']
        with open(work / 'output.txt', 'wb') as output:
            start = time.perf_counter()
            code = subprocess.run(command, cwd=app, env=env, stdout=output,
                                  stderr=subprocess.STDOUT, timeout=900).returncode
            seconds = time.perf_counter() - start
        text = (work / 'output.txt').read_text('utf-8', 'replace')
        found = re.search(r'native-build: units=(\d+) reused=(\d+) jobs=(\d+) '
                          r'compile=([\d.]+)s link=([\d.]+)s', text)
        if code or not found:
            raise SystemExit(text[-3000:])
        units, reused, jobs = (int(found[i]) for i in (1, 2, 3))
        print(f'{title:22}{seconds:6.1f} s  {units - reused:3} of {units} C sources compiled, '
              f'{jobs} at a time, in {float(found[4]):.1f} s, link {float(found[5]):.1f} s',
              flush=True)
        program, = (app / 'build').glob('*.exe')
        return units - reused, program.read_bytes()

    print(f'{os.cpu_count()} processors')
    compiled, first = build('first build', 'cache')
    assert compiled, 'the cache was not empty'
    compiled, second = build('unchanged', 'cache')
    assert not compiled and second == first
    (app / 'main.tsx').write_text(source.replace('Click me', 'Press me'), 'utf-8')
    compiled, changed = build('one text changed', 'cache')
    assert not compiled and changed != first
    compiled, alone = build('the same, empty cache', 'empty')
    assert compiled and alone == changed


if __name__ == '__main__':
    main()
