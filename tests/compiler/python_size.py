#!/usr/bin/env python3
"""Keep closed scalar calls and native callback bindings free of Python helpers."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*args):
    return subprocess.check_output(args, cwd=ROOT, timeout=90,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def encode(source, image):
    run('build/ziran-compile', 'encode', source, '-o', image)
    return image.stat().st_size


def modules(image):
    details = json.loads(run('build/ziran-compile', 'inspect', image, '--details'))
    return {m['id'] for m in details['modules']}


def verify(directory):
    py, ts = directory / 'py.zx', directory / 'ts.zx'
    for name in ('sum', 'lua-total', 'greetings', 'wasm4'):
        example = ROOT / 'examples' / name
        size = encode(example / 'main.py', py)
        reference = encode(example / 'main.ts', ts)
        print(name, size, reference, flush=True)
        if name == 'wasm4':
            assert size <= reference + 1024
            assert modules(py) == modules(ts) | {'binding.c'}
            assert {'cart.c', 'binding.c'} <= modules(py)
        else:
            assert size <= 1024
            assert run('build/ziran-run', py) == run('build/ziran-run', ts)

    # The numeric adapter uses a static C table of operator names. A missed
    # name silently loses the float result type for integral results.
    operators = ROOT / 'tests/coverage/python/programs/import_operator.py'
    encode(operators, py)
    assert run('build/ziran-run', py) == run(sys.executable, '-I', operators)

    source, helper = directory / 'main.py', directory / 'arithmetic.py'
    source.write_text('from arithmetic import scale as f\n'
                      'print(f(2.5), -0.0, int(-2.7), sum([1, 2]), len((3, 4)))\n')
    for factor in (2, 3):
        helper.write_text(f'def scale(x):\n    return x * {factor}\n')
        assert encode(source, py) <= 1024
        expected = run(sys.executable, '-B', '-S', source)
        assert run('build/ziran-run', py) == expected
        assert run('./ziran', 'run', source) == expected
    source.write_text('def label(x):\n    return "λ=" + str(x / 4)\nprint(label(3))\n')
    assert encode(source, py) <= 1024
    assert run('build/ziran-run', py) == run(sys.executable, '-B', '-S', source)
    # Observable initialization, nontrivial signatures and shadowed names must survive.
    helper.write_text('print("init")\ndef scale(x=3):\n    return x + 5\n')
    for program in ('from arithmetic import scale\nprint(scale())\n',
                    'def str(x):\n    return "custom"\nprint(str(42))\n',
                    'try:\n    print(3 / 0)\nexcept ZeroDivisionError:\n    print("zero")\n'):
        source.write_text(program)
        encode(source, py)
        assert run('build/ziran-run', py) == run(sys.executable, '-B', '-S', source)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='python-size-') as temp:
        verify(Path(temp))
