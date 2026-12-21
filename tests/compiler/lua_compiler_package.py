#!/usr/bin/env python3
"""Build and exercise the optional source-to-ZX01 compiler package."""
import argparse
import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    manifest = ROOT / 'src/compiler/frontends/lua/runtime-package.json'
    package = json.loads(manifest.read_text())
    sources = [ROOT / 'src/compiler' / item for item in package['sources']]
    executable = build / 'lua-compiler-package-check'
    subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu11', '-O1', '-g',
                    '-Wall', '-Wextra', '-Werror', '-DZIRAN_NATIVE', '-Isrc',
                    'tests/compiler/lua_compiler_package.c', 'src/zx/context.c',
                    *map(str, sources),
                    str(build / 'libzx.a'), '-lm', '-ldl', '-pthread',
                    '-o', str(executable)], cwd=ROOT, check=True)
    subprocess.run([str(executable)], cwd=ROOT, check=True)
    env = {**os.environ, 'ZIRAN_ROOT': str(ROOT), 'BUILD_DIR': str(build)}
    compiler = build / 'ziran-compile'
    fixture = ROOT / 'tests/zx-image/lua-compile.c'
    native = build / 'lua-compile'
    subprocess.run([str(compiler), 'run', str(fixture)], cwd=ROOT, env=env, check=True)
    subprocess.run([str(compiler), 'build', str(fixture), '--target', 'native',
                    '-o', str(native)], cwd=ROOT, env=env, check=True)
    subprocess.run([str(native)], cwd=ROOT, env=env, check=True)
    print('PASS: production interpreter and native compiler-package providers')


if __name__ == '__main__':
    main()
