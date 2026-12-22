#!/usr/bin/env python3
"""A Python program links only the support code it can reach, and behaves like CPython."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# Most of it is the package ziran/react and the calls into it.
WINDOW = 95_000


def run(*args):
    result = subprocess.run([str(a) for a in args], cwd=ROOT, text=True, capture_output=True, timeout=120,
                            env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    # CPython ends with the exception; the lines above it name files.
    last = result.stderr.strip().splitlines()[-1:] if result.returncode else []
    return result.returncode, result.stdout, last


with tempfile.TemporaryDirectory(prefix='python-linking-') as temp:
    image = Path(temp) / 'program.zx'
    for source in sorted((ROOT / 'tests/compiler/python_linking').glob('*.py')):
        assert run('build/ziran-compile', 'build', source, '-o', image)[0] == 0, source
        ours, expected = run('build/ziran-run', image), run(sys.executable, '-I', source)
        assert ours == expected, f'{source.name}\n{ours}\n{expected}'
    assert run('build/ziran-compile', 'build', 'examples/hello-window/main.py', '-o', image)[0] == 0
    size = image.stat().st_size
    assert size < WINDOW, f'hello-window.py is {size} bytes'
print(f'PASS Python links what a program reaches; hello-window.py is {size} bytes')
