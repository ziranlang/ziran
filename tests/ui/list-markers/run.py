#!/usr/bin/env python3
"""Run the shared native list counter and CSS regression without a display."""
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
makefile = (ROOT / 'Makefile').read_text()
sources = set(re.findall(r'src/ui/css/[\w_]+\.c', makefile))
with tempfile.TemporaryDirectory(prefix='ziran-list-markers-') as directory:
    executable = Path(directory) / 'counters'
    subprocess.run(['tests/standalone-cc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror',
                    '-Isrc', 'tests/ui/list-markers/counters.c', *sorted(sources),
                    '-lm', '-o', str(executable)], cwd=ROOT, check=True)
    subprocess.run([str(executable)], check=True)
