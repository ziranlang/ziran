#!/usr/bin/env python3
"""Python dictionaries and operators: rules, foreign writes and access cost."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ROOT / 'tests/compiler/python_dict'


def run(*args):
    return subprocess.check_output([str(a) for a in args], cwd=ROOT, text=True, timeout=300,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def main():
    compiler = 'build/ziran-compile'
    expected = {**{name: run(sys.executable, '-I', '-B', PROGRAMS / (name + '.py'))
                   for name in ('rules', 'operators')},
                'shared': (PROGRAMS / 'shared.txt').read_text(),
                'cost': 'constant\n'}
    with tempfile.TemporaryDirectory(prefix='python-dict-') as temp:
        for name, text in expected.items():
            source, program = PROGRAMS / (name + '.py'), Path(temp) / name
            run(compiler, 'build', source, '--target', 'native', '-o', program)
            for kind, output in (('interpreted', run(compiler, 'run', source)),
                                 ('native', run(program))):
                if output != text:
                    raise AssertionError(f'{name} {kind}:\n{output}\nexpected:\n{text}')
    print('PASS Python dictionaries and operators')


if __name__ == '__main__':
    main()
