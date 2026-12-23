#!/usr/bin/env python3
"""A Python program of many files runs as in CPython, with one set of support functions."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
MAIN = Path(__file__).with_suffix('') / 'main.py'


def run(*args):
    result = subprocess.run([str(a) for a in args], cwd=ROOT, text=True, timeout=300,
                            capture_output=True, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    return result.returncode, result.stdout, result.stderr


def build(source, output, target='zx'):
    code, _, errors = run('build/ziran-compile', 'build', source, '--target', target, '-o', output)
    return code, errors


def main():
    code, expected, errors = run(sys.executable, '-E', '-s', '-B', MAIN)
    assert not code, errors
    with tempfile.TemporaryDirectory(prefix='python-modules-') as temp:
        temp = Path(temp).resolve()
        assert build(MAIN, temp / 'main.zx') == (0, '')
        result = run('build/ziran-run', temp / 'main.zx')
        assert result == (0, expected, ''), result
        assert build(MAIN, temp / 'main', 'native') == (0, '')
        assert run(temp / 'main')[:2] == (0, expected)

        # A second file adds its own code and no second copy of the support functions.
        whole, first, second = temp / 'whole.py', temp / 'first.py', temp / 'second.py'
        second.write_text('def count(words):\n    return {word: len(word) for word in words}\n')
        first.write_text('from second import count\nprint(count(["a", "bc"]))\n')
        whole.write_text(second.read_text() + 'print(count(["a", "bc"]))\n')
        for source in (first, whole):
            assert build(source, source.with_suffix('.zx')) == (0, '')
        extra = first.with_suffix('.zx').stat().st_size - whole.with_suffix('.zx').stat().st_size
        assert extra < 12000, extra

        # A mistake is reported in the file that has it.
        second.write_text('value = 1\nprint(valeu)\n')
        code, errors = build(first, temp / 'bad.zx')
        assert code and f"{second}:2:7: Python: unknown name 'valeu'" in errors, errors
        first.write_text('import nowhere\n')
        code, errors = build(first, temp / 'bad.zx')
        assert code and f"{first}:1:1: Python: no module named 'nowhere'" in errors, errors
    print('PASS Python programs of many files')


main()
