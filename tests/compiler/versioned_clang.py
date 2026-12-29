#!/usr/bin/env python3
"""Exercise the native Catch build on a host with only versioned Clang.

Run after building the SDK, for example on Debian with clang-19 and lld-19:
PATH=/usr/bin:/bin ZIRAN_CLANG=clang-19 python3 tests/compiler/versioned_clang.py
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'
RUNNER = ROOT / 'build/ziran-run'


def main():
    clang = os.environ.get('ZIRAN_CLANG')
    if not clang or not shutil.which(clang):
        raise SystemExit('Set ZIRAN_CLANG to an installed versioned Clang executable')
    if shutil.which('clang'):
        raise SystemExit('Use a PATH without unversioned clang for this regression test')

    with tempfile.TemporaryDirectory(prefix='versioned-clang-') as directory:
        work = Path(directory)
        image = work / 'catch.zx'
        program = work / 'catch'
        # The SDK make invocation does not export CC to subsequent build steps.
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(work / 'cache'))
        env.pop('CC', None)

        def run(*args):
            return subprocess.run(args, cwd=ROOT, env=env, check=True, text=True,
                                  stdout=subprocess.PIPE, timeout=300).stdout.strip()

        run(COMPILER, 'build', 'examples/gdx/Catch.java', '-o', image)
        interpreted = run(RUNNER, image)
        run('sh', 'tools/native-env', COMPILER, 'build', image, '--target', 'native', '-o', program)
        native = run(program)
        if interpreted != '4' or native != '4':
            raise SystemExit(f'Expected 4 from both builds, got ZX {interpreted!r} and native {native!r}')
        print(f'PASS Catch with {clang} and no unversioned clang on PATH, ZX and native both returned 4')


if __name__ == '__main__':
    main()
