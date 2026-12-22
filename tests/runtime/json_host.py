#!/usr/bin/env python3
"""Runs the C test of the json module's host codec against the runtime."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]

with tempfile.TemporaryDirectory(prefix='ziran-json-host-') as directory:
    binary = Path(directory) / 'host'
    subprocess.run(['cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Isrc',
                    'modules/json/tests/host.c', 'modules/json/host.c',
                    'src/zx/context.c', 'build/libzx.a', '-lm', '-o', binary],
                   cwd=ROOT, check=True)
    subprocess.run([binary], check=True, timeout=60)
