#!/usr/bin/env python3
"""A build whose header changes while it compiles never mixes two versions."""
import os
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
STEADY = ROOT / 'tools/build-steady.sh'
# Compiles one half, lets EDIT change the header, then compiles the other half.
BUILD = 'cat in/a.h > out; echo run >> runs; sh -c "$EDIT"; cat in/a.h >> out'


def steady(folder, command, edit=''):
    return subprocess.run(['sh', STEADY, 'out', 'in/a.h', '--', 'sh', '-c', command], cwd=folder,
                          env=dict(os.environ, EDIT=edit), capture_output=True, text=True)


def build(folder, edit):
    (folder / 'in').mkdir(parents=True)
    header = folder / 'in/a.h'
    header.write_text('1\n')
    os.utime(header, (1, 1))
    result = steady(folder, BUILD, edit)
    return result, (folder / 'out').read_text(), len((folder / 'runs').read_text().splitlines())


with tempfile.TemporaryDirectory(prefix='steady-') as temp:
    temp = Path(temp)
    started = time.time()
    result, text, runs = build(temp / 'quiet', 'sleep 0.5')
    assert (result.returncode, text, runs) == (0, '1\n1\n', 1), (result, text, runs)
    # The output is as old as the start, so make sees an edit after the last read.
    assert (temp / 'quiet/out').stat().st_mtime < started + 0.4
    result, text, runs = build(temp / 'once', 'test -e done || { sleep 0.05; echo 2 > in/a.h; }; : > done')
    assert (result.returncode, text, runs) == (0, '2\n2\n', 2), (result, text, runs)
    result, text, runs = build(temp / 'always', 'sleep 0.05; echo x >> in/a.h')
    assert result.returncode == 1 and runs == 3, (result, runs)
    assert result.stderr == 'sources changed during the build, run it again: in/a.h\n', result.stderr
    assert steady(temp / 'quiet', 'exit 7').returncode == 7
print('PASS builds start again when an input changes')
