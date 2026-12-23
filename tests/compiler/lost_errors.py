#!/usr/bin/env python3
"""An error of an async function that nobody catches ends a program with code 1, as in
Node, and leaves an app with a window running. It is reported once, with its trace."""
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = Path(__file__).with_suffix('')
# The output and the lost error in Node 22, or None where every error is caught.
EXPECTED = {
    'plain': ('', 'RangeError: lost', ('in inner', 'in f')),
    'reject': ('main\n', 'Error: alone', ()),
    'value': ('', 'text only', ()),
    'same_turn': ('caught x\n', None, ()),
    'late': ('', 'Error: late', ()),
    'all': ('', 'Error: bad 1', ('bad',)),
    'all_ok': ('bad 1\n2\nbad 5\n', None, ()),
    'finally': ('cleanup\n', 'Error: from finally', ('in f',)),
    'timer': ('', 'Error: in timer', ('traceback',)),
    'timer_sync': ('', 'Error: sync timer', ()),
    'nested': ('', 'TypeError: deep', ('in a',)),
    'nested_ok': ('micro\ngot deep\n', None, ()),
    'then': ('', 'Error: in then', ()),
    'awaited_later': ('ok held\n', None, ()),
    'generator': ('1\n', 'Error: gen', ()),
    'two': ('', 'Error: one', ()),
}
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT))
COMPILER, RUNNER = ROOT / 'build/ziran-compile', ROOT / 'build/ziran-run'


def run(*command: object, **options: object) -> subprocess.CompletedProcess:
    return subprocess.run([str(part) for part in command], capture_output=True, text=True,
                          timeout=300, env=ENV, **options)


def build(*command: object) -> None:
    done = run(COMPILER, 'build', *command)
    assert not done.returncode, done.stderr


def check(name: str, done: subprocess.CompletedProcess) -> None:
    output, error, trace = EXPECTED[name]
    assert done.stdout == output, (name, done.stdout, done.stderr)
    assert done.returncode == (1 if error else 0), (name, done.returncode, done.stderr)
    if error:
        assert done.stderr.startswith(f'ziran: {error}\n'), (name, done.stderr)
        assert done.stderr.count('ziran:') == 1, (name, done.stderr)
    else:
        assert not done.stderr, (name, done.stderr)
    for part in trace:
        assert part in done.stderr, (name, done.stderr)


def window(program: Path, *command: object) -> None:
    """The window stays open after an error at the start and one in a timer."""
    clean = {key: value for key, value in ENV.items() if key != 'WAYLAND_DISPLAY'}
    log = program.with_suffix('.log')
    with log.open('w') as out:
        code = subprocess.run(['xvfb-run', '-a', 'timeout', '4', *map(str, command)],
                              stdout=out, stderr=out, env=clean, timeout=60).returncode
    text = log.read_text()
    assert code == 124, (command, code, text)
    assert text.count('RangeError: lost start') == 1 == text.count('RangeError: lost timer'), text
    assert 'in later' in text, text


with tempfile.TemporaryDirectory(prefix='lost-errors-') as temp:
    for name in EXPECTED:
        source, image = PROGRAMS / f'{name}.ts', Path(temp) / f'{name}.zx'
        build(source, '-o', image)
        check(name, run(RUNNER, image))
    for name in ('plain', 'all', 'all_ok', 'timer', 'same_turn'):
        app = Path(temp) / name
        build(PROGRAMS / f'{name}.ts', '--target', 'native', '-o', app)
        check(name, run(app))
    page = run(COMPILER, 'run', PROGRAMS / 'page.js')
    assert page.stdout == 'event quiet\nnext\nevent loud\n', page
    assert page.returncode == 1 and page.stderr == 'ziran: Error: loud\n', page
    if shutil.which('xvfb-run'):
        image, app = Path(temp) / 'window.zx', Path(temp) / 'window'
        build(PROGRAMS / 'window.tsx', '-o', image)
        window(image, RUNNER, image)
        build(PROGRAMS / 'window.tsx', '--target', 'native', '-o', app)
        window(app, app)
print('PASS lost errors end a program and are reported in an app')
