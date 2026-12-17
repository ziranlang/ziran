#!/usr/bin/env python3
"""Run real pthread ownership stress; --tsan instruments every shared access."""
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
