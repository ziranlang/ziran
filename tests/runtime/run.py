#!/usr/bin/env python3
"""Run real pthread ownership stress, then the linear memory implementation.
--tsan instruments every shared access in the first."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--tsan', action='store_true')
args = parser.parse_args()
root = Path(__file__).resolve().parents[2]
with tempfile.TemporaryDirectory(prefix='ziran-threading-') as temporary:
    binary = str(Path(temporary) / 'threading')
    command = [os.environ.get('CC', 'clang-19'), '-std=c99', '-g', '-O1',
               '-Wall', '-Wextra', '-Werror', '-pthread']
    if args.tsan:
        command += ['-fsanitize=thread', '-fno-omit-frame-pointer']
    command += ['src/runtime/threading.c', 'tests/runtime/threading.c', '-o', binary]
    subprocess.run(command, cwd=root, check=True)
    subprocess.run([binary], cwd=root, check=True,
                   env={**os.environ, 'TSAN_OPTIONS': 'halt_on_error=1'})
    subprocess.run(['make', '-s', '-j1', 'build/libzx.a'], cwd=root, check=True)
    binary = str(Path(temporary) / 'memory')
    subprocess.run([os.environ.get('CC', 'clang-19'), '-std=gnu11', '-g', '-O1', '-Isrc',
                    '-Wall', '-Wextra', '-fsanitize=address,undefined',
                    '-fno-sanitize-recover=undefined', 'tests/runtime/memory.c',
                    'src/zx/context.c', 'build/libzx.a', '-lm', '-o', binary],
                   cwd=root, check=True)
    subprocess.run([binary], cwd=root, check=True)
