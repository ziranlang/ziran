#!/usr/bin/env python3
"""Runs the C test of the json module's host codec against the runtime."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# The sources of the portable runtime, which every compiler can build.
PORTABLE = [path for path in (ROOT / 'zx-runtime/portable.mk').read_text().split()
            if path.endswith('.c')]

with tempfile.TemporaryDirectory(prefix='ziran-json-host-') as directory:
    binary = Path(directory) / 'host'
    subprocess.run([ROOT / 'tests/standalone-cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Isrc',
                    'modules/json/tests/host.c', 'modules/json/host.c',
                    'src/zx/context.c', '-DZX_PORTABLE', *PORTABLE, '-lm', '-o', binary],
                   cwd=ROOT, check=True)
    subprocess.run([binary], check=True, timeout=60)
