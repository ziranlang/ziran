#!/usr/bin/env python3
"""Build and exercise the optional source-to-ZX01 compiler package."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CC = ROOT / 'tests/standalone-cc'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    manifest = ROOT / 'src/compiler/frontends/lua/runtime-package.json'
    package = json.loads(manifest.read_text())
    sources = [ROOT / 'src/compiler' / item for item in package['sources']]
    executable = build / 'lua-compiler-package-check'
    # Build the runtime with its own flags, keeping -Werror on the package and test.
    with tempfile.TemporaryDirectory(dir=build) as directory:
        objects = []
        runtime = (ROOT / 'zx-runtime/portable.mk').read_text().split()
        portable = [path for path in runtime if path.endswith('.c')]
        package_sources = ['tests/compiler/lua_compiler_package.c', 'src/zx/context.c', *sources]
        for files, flags in [
            (portable, ['-std=c11', '-O2', '-DZX_PORTABLE']),
            (package_sources, ['-std=gnu11', '-O1', '-g', '-Wall', '-Wextra', '-Werror', '-DZIRAN_NATIVE']),
        ]:
            for path in files:
                obj = Path(directory) / (Path(path).name + '.o')
                subprocess.run([CC, *flags, '-Isrc', '-pthread', '-c', path, '-o', obj], cwd=ROOT, check=True)
                objects.append(obj)
        subprocess.run([CC, *objects, '-lm', '-ldl', '-pthread', '-o', executable], cwd=ROOT, check=True)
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
