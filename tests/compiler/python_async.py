#!/usr/bin/env python3
"""Python await, asyncio.run and asyncio.sleep against CPython."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ROOT / 'tests/compiler/python_async'
SETUP = '''import asyncio
from asyncio import run
async def later():
    return 1
def go():
    return asyncio.run(later())
'''
PLACE = 'asyncio.run works in the main module'
REJECTED = {
    'f = go': PLACE,
    'f = run': PLACE,
    'f = asyncio.run': PLACE,
    'f = lambda: go()': PLACE,
    'class A:\n    def m(self):\n        return go()': PLACE,
    'print(list(go() for i in range(2)))': PLACE,
    'go = 3': PLACE,
    'def h(go):\n    return go': PLACE,
    'def go():\n    return 1': PLACE,
    '@print\ndef h():\n    return go()': PLACE,
    'def h():\n    yield go()': PLACE,
    'print(globals()["go"])': 'globals() cannot hand out',
    'asyncio.no_such_method(later())': 'asyncio.no_such_method is not supported',
    'from asyncio import NoSuchClass': 'asyncio.NoSuchClass is not supported',
}


def run(*args):
    done = subprocess.run([str(a) for a in args], cwd=ROOT, text=True, timeout=300,
                          capture_output=True, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    return done.returncode, done.stdout, done.stderr


def main():
    compiler = 'build/ziran-compile'
    with tempfile.TemporaryDirectory(prefix='python-async-') as temp:
        for name in ('forms', 'values', 'runner', 'synchronization', 'uncaught', 'lost'):
            source, program = PROGRAMS / (name + '.py'), Path(temp) / name
            expected = run(sys.executable, '-I', '-B', source)[:2]
            built = run(compiler, 'build', source, '--target', 'native', '-o', program)
            assert built[0] == 0, built
            for command in ((compiler, 'run', source), (program,)):
                output = run(*command)
                if output[:2] != expected:
                    raise AssertionError(f'{command}:\n{output}\nexpected:\n{expected}')
                if name == 'lost':
                    errors = output[2]
                    assert errors.count('never retrieved') == 2, errors
                    assert 'ValueError: lost' in errors and 'ValueError: second' in errors, errors
        (Path(temp) / 'ziran.toml').touch()
        bad = Path(temp) / 'bad.py'
        for text, message in REJECTED.items():
            bad.write_text(SETUP + text + '\n')
            status, _, errors = run(compiler, 'build', bad, '-o', Path(temp) / 'bad.zx')
            assert status and message in errors, (text, status, errors)
        # An imported module cannot turn its functions into promises.
        bad.write_text(SETUP)
        user = Path(temp) / 'user.ts'
        user.write_text('import { go } from "./bad.py";\nexport function main() { go(); }\n')
        status, _, errors = run(compiler, 'build', user, '-o', Path(temp) / 'user.zx')
        assert status and PLACE in errors, (status, errors)
    print('PASS Python await and asyncio')


if __name__ == '__main__':
    main()
