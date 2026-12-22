#!/usr/bin/env python3
"""Weak tables under collection: interpreted, native and with AddressSanitizer."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ROOT / 'tests/compiler/weak_tables'


def run(*args, **env):
    return subprocess.check_output([str(a) for a in args], cwd=ROOT, text=True, timeout=900,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT), **env))


def main():
    compiler = 'build/ziran-compile'
    for name in ('main.ts', 'speed.ts'):
        assert run(compiler, 'run', PROGRAMS / name).startswith('PASS'), name
    with tempfile.TemporaryDirectory(prefix='weak-') as temp:
        checked = Path(temp) / 'cc'
        checked.write_text(f'#!/bin/sh\nexec {os.environ.get("CC", "cc")} -fsanitize=address -g "$@"\n')
        checked.chmod(0o755)
        for name, env in (('native', {}), ('asan', {'CC': str(checked)})):
            program = Path(temp) / name
            run(compiler, 'build', PROGRAMS / 'main.ts', '--target', 'native', '-o', program, **env)
            assert name != 'asan' or b'__asan_init' in program.read_bytes()
            output = run(program, ASAN_OPTIONS='detect_leaks=0')
            assert output.startswith('PASS'), name
    print('PASS weak tables, native and with AddressSanitizer')


if __name__ == '__main__':
    main()
