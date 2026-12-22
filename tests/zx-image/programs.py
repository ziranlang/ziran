#!/usr/bin/env python3
"""Run the specification's programs in every engine, and check that compiled
images are canonical.

Run: python3 tests/zx-image/programs.py [interpreter] [native] [web] [canonical]
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SPEC = ROOT / 'spec/zx-spec/tests'
COMPILER = ROOT / 'build/ziran-compile'
NATIVE = ['tests/zx-image/run-native.c', 'src/zx/context.c', 'src/zx/compiled.c']
# What the browser runner lacks. The specification's audit lists each one.
WEB_SKIPS = {
    'handler-runs-before-unwinding': 'HANDLE_CALL needs the C engine',
    'fibers-take-turns': 'fibers need the C engine',
    'engine-storage': 'byte strings and collector control need the C engine',
    'trap-bytes': 'byte strings need the C engine',
    'awaitables-settle-once': 'awaitables need the C engine',
    'reactions-and-jobs-share-the-queue': 'awaitables need the C engine',
    'bodies-can-name-who-settles-them': 'awaitables need the C engine',
    'each-module-sees-its-own-members': 'awaitables need the C engine',
    'tasks-run-in-order': 'awaitables need the C engine',
    'settled-values-are-awaited-anywhere': 'awaitables need the C engine',
    'builtin-results': 'awaitables need the C engine',
}
SOURCES = [
    *(f'examples/hello-world/main.{name}' for name in ('ts', 'tsx', 'js', 'lua', 'py', 'java', 'c')),
    *(f'examples/hello-window/main.{name}' for name in ('tsx', 'jsx', 'lua', 'c')),
    *(f'examples/greetings/{name}' for name in
      ('main.ts', 'main.js', 'main.lua', 'main.py', 'Main.java', 'main.c')),
    'examples/sum/main.ts', 'examples/counter/main.tsx', 'examples/account-forms/main.tsx',
]


def run(*args, **options):
    subprocess.run([str(arg) for arg in args], cwd=ROOT, check=True, **options)


def programs(engine, command, skips=()):
    print(f'{engine}: ', end='', flush=True)
    run(sys.executable, SPEC / 'run.py', '--runner', command,
        *(part for name, reason in dict(skips).items() for part in ('--skip', f'{name}={reason}')))


def interpreter(_):
    programs('interpreter', f'{ROOT}/build/ziran-run {{}}')


def native(work):
    # Compile what every program shares once, then only each program's own code.
    shared = [work / f'{Path(source).stem}.o' for source in NATIVE]
    for source, target in zip(NATIVE, shared):
        run('clang', '-std=gnu11', '-O2', '-DZX_PORTABLE', '-Isrc', '-c', source, '-o', target)
    script = work / 'native.sh'
    script.write_text(f'''#!/bin/sh
set -e
trap 'rm -f "{work}/$$".*' EXIT
"{COMPILER}" emit-native "$1" -o "{work}/$$.ll"
clang -O2 -Wno-override-module "{work}/$$.ll" {' '.join(map(str, shared))} \\
  "{ROOT}/build/libzx.a" -lm -o "{work}/$$.run"
"{work}/$$.run" "$1"
''')
    programs('native', f'sh {script} {{}}')


def web(work):
    bundle = work / 'run-image.mjs'
    run('node_modules/.bin/esbuild', 'tests/zx-image/run-image.ts', '--bundle', '--platform=node',
        '--format=esm', '--target=node22', '--loader:.wasm=binary', '--log-level=error',
        '--define:__ZIRAN_PRECOMPILED_IMAGE__=false', f'--outfile={bundle}')
    programs('web', f'node {bundle} {{}}', WEB_SKIPS)


def canonical(work):
    images = []
    for source in SOURCES:
        images.append(work / (source.replace('/', '-') + '.zx'))
        run(COMPILER, 'encode', source, '-o', images[-1], stdout=subprocess.DEVNULL,
            env={**os.environ, 'ZIRAN_ROOT': str(ROOT)})
    run(sys.executable, SPEC / 'canonical.py', *images)
    print(f'canonical: {len(images)} compiled images')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    checks = [interpreter, native, web, canonical]
    names = [check.__name__ for check in checks]
    parser.add_argument('checks', nargs='*', metavar='CHECK', help=', '.join(names))
    chosen = parser.parse_args().checks or names
    if unknown := set(chosen) - set(names):
        parser.error(f'unknown check {min(unknown)}')
    run('make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run', 'build/libzx.a',
        'build/zx-reader.wasm')
    with tempfile.TemporaryDirectory(prefix='ziran-programs-') as directory:
        for check in checks:
            if check.__name__ in chosen:
                check(Path(directory))


if __name__ == '__main__':
    main()
