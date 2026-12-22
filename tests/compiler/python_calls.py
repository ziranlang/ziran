#!/usr/bin/env python3
"""Calls from Python into packages, and the same call forms in other languages."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ROOT / 'tests/compiler/python_calls'


def run(*args):
    return subprocess.check_output([str(a) for a in args], cwd=ROOT, text=True, timeout=300,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def main():
    compiler = 'build/ziran-compile'
    with tempfile.TemporaryDirectory(prefix='python-calls-') as temp:
        for name in ('python_calls', 'python_typed_import'):
            source, program = ROOT / 'tests/compiler' / name / 'main.py', Path(temp) / name
            assert run(compiler, 'run', source).startswith('PASS'), name
            run(compiler, 'build', source, '--target', 'native', '-o', program)
            assert run(program).startswith('PASS'), name + ' native'
    expected = run(compiler, 'run', PROGRAMS / 'forms.ts')
    assert len(expected.splitlines()) == 10
    for suffix in ('py', 'js', 'lua'):
        if run(compiler, 'run', PROGRAMS / ('forms.' + suffix)) != expected:
            raise AssertionError(f'forms.{suffix} differs from forms.ts')
    print('PASS Python calls into packages')


if __name__ == '__main__':
    main()
