#!/usr/bin/env python3
"""A Python program links only the support code it can reach, and behaves like CPython."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# Most of it is the package ziran/react.
WINDOW = 12_000


def run(*args):
    result = subprocess.run([str(a) for a in args], cwd=ROOT, text=True, capture_output=True, timeout=120,
                            env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    # CPython ends with the exception; the lines above it name files.
    last = result.stderr.strip().splitlines()[-1:] if result.returncode else []
    return result.returncode, result.stdout, last


with tempfile.TemporaryDirectory(prefix='python-linking-') as temp:
    image = Path(temp) / 'program.zx'
    for source in sorted((ROOT / 'tests/compiler/python_linking').glob('*.py')):
        assert run('build/ziran-compile', 'build', source, '-o', image)[0] == 0, source
        ours, expected = run('build/ziran-run', image), run(sys.executable, '-I', source)
        assert ours == expected, f'{source.name}\n{ours}\n{expected}'
    folder = ROOT / 'tests/compiler/python_linking/dictionaries'
    assert run('build/ziran-compile', 'build', folder / 'main.py', '-o', image)[0] == 0
    ours = run('build/ziran-run', image)
    assert ours[1] == (folder / 'expected.txt').read_text(), ours

    def size(source):
        assert run('build/ziran-compile', 'build', source, '-o', image)[0] == 0, source
        return image.stat().st_size

    hello = size('examples/hello-window/main.py')
    assert hello < WINDOW, f'hello-window.py is {hello} bytes'
    # Packages can take the values of a plain view as they are. A Python function, a
    # float or a look at a value needs the boundary and the support code.
    view = (ROOT / 'tests/compiler/python_linking/window/card.py').read_text()
    assert size('tests/compiler/python_linking/window/card.py') < WINDOW
    program = Path(temp) / 'view.py'
    for old, new in (('None, 7', 'props(onClick=lambda e: None), 7'), ('padding=20', 'padding=20.5'),
                     ('None, "a"', 'None, f"a{1}"'), ('None, "a"', 'None, base.color'),
                     ('props(padding=20)', 'props(**{"padding": 20})'),
                     ('card("one", "x")', 'card("one")')):
        assert old in view
        program.write_text(view.replace(old, new))
        assert size(program) > WINDOW, new
    # Real windows, as bytes. A smaller number belongs here as soon as it is reached.
    for name, limit in (('counter', 200_000), ('field', 290_000), ('list', 232_000)):
        actual = size(f'tests/compiler/python_linking/window/{name}.py')
        assert actual < limit, f'{name}.py is {actual} bytes'
print(f'PASS Python links what a program reaches; hello-window.py is {hello} bytes')
