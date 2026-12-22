#!/usr/bin/env python3
"""Call collection methods on conditional and union values, interpreted and native."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAM = ROOT / 'tests/compiler/union_methods/main.ts'


def run(*command):
    return subprocess.check_output([str(c) for c in command], cwd=ROOT, text=True, timeout=300,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def main():
    assert run('build/ziran-compile', 'run', PROGRAM).startswith('PASS')
    with tempfile.TemporaryDirectory(prefix='union-') as temp:
        program = Path(temp) / 'program'
        run('build/ziran-compile', 'build', PROGRAM, '--target', 'native', '-o', program)
        assert run(program).startswith('PASS')
    print('PASS methods of union values, interpreted and native')


if __name__ == '__main__':
    main()
