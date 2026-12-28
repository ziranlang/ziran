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
    # CPython writes the trace before the message, Ziran after it.
    message = result.stderr.split('\nstack traceback:')[0].removeprefix('ziran: ').strip()
    last = message.splitlines()[-1:] if result.returncode else []
    return result.returncode, result.stdout, last


def check_code_metadata(folder):
    # Only the importing module explicitly requests function metadata. Both
    # functions start on the same line and must keep separate code objects.
    helper = folder / 'code_helper.py'
    program = folder / 'inspect_code.py'
    helper.write_text('import sys\n'
                      'def keep(fn): return fn\n'
                      '@keep\n'
                      'def probe(arg):\n'
                      '    return sys._getframe().f_code, arg + 3\n')
    program.write_text('import sys, code_helper\n'
                       'def keep(fn): return fn\n'
                       '@keep\n'
                       'def probe(arg):\n'
                       '    return sys._getframe().f_code, arg + 7\n'
                       'for fn in (code_helper.probe, probe):\n'
                       '    code, result = fn(5)\n'
                       '    print(result, code is fn.__code__, code.co_consts, code.co_varnames)\n'
                       '    print(code.co_filename.endswith("code_helper.py"), code.co_firstlineno)\n')
    expected = subprocess.check_output([sys.executable, '-E', '-s', '-B', program],
                                       cwd=folder, timeout=30)
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(folder / 'metadata-cache'))
    image = folder / 'inspect.zx'
    # The second compile can read both syntax trees from the project cache.
    for _ in range(2):
        subprocess.run([ROOT / 'build/ziran-compile', 'source', program, '-o', image],
                       cwd=folder, env=env, timeout=60, check=True)
        result = subprocess.run([ROOT / 'build/ziran-run', image], cwd=folder,
                                env=dict(env, PATH=''), capture_output=True, timeout=30, check=True)
        assert result.stdout == expected and not result.stderr, (expected, result)


def check_script_cache(folder):
    # Python range and remainder expressions can link implicit SDK libraries.
    # Their fixed paths allow reuse, but a changed sibling must still relink.
    program = folder / 'cached.py'
    helper = folder / 'numbers_for_cache.py'
    program.write_text('from numbers_for_cache import limit\n'
                       'print([i % 3 for i in range(limit)])\n')
    cache = folder / 'cache'
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(cache))
    command = [ROOT / 'build/ziran-compile', 'run', program]
    for limit in (5, 8):
        helper.write_text(f'limit = {limit}\n')
        reference = subprocess.check_output([sys.executable, '-E', '-s', '-B', program],
                                            cwd=folder, timeout=30)
        assert subprocess.check_output(command, cwd=folder, env=env, timeout=30) == reference
        image, = cache.glob('ziran/projects/*/compiler/zx01/*')
        stamp = image.stat().st_ctime_ns
        assert subprocess.check_output(command, cwd=folder, env=env, timeout=30) == reference
        assert image.stat().st_ctime_ns == stamp, 'warm Python run rewrote the linked image'


with tempfile.TemporaryDirectory(prefix='python-linking-') as temp:
    if sys.platform == 'linux':
        check_script_cache(Path(temp))
        check_code_metadata(Path(temp))
    image = Path(temp) / 'program.zx'
    for source in sorted((ROOT / 'tests/compiler/python_linking').glob('*.py')):
        assert run('build/ziran-compile', 'build', source, '-o', image)[0] == 0, source
        ours, expected = run('build/ziran-run', image), run(sys.executable, '-I', source)
        assert ours == expected, f'{source.name}\n{ours}\n{expected}'
    # Internal C helpers must never appear as Python stack frames. Exercise
    # saved images and both cold and warm launches of the same program.
    trace = ROOT / 'tests/coverage/python/programs/tracebacks.py'
    reference = run(sys.executable, '-I', trace)
    assert reference[0] == 0 and reference[1]
    assert run('build/ziran-compile', 'build', trace, '-o', image)[0] == 0
    assert run('build/ziran-run', image) == reference
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=temp)
    for _ in range(2):
        output = subprocess.check_output([ROOT / 'build/ziran-compile', 'run', trace],
                                         cwd=ROOT, env=env, text=True, timeout=120)
        assert output == reference[1], 'Python traceback changed during script launch'

    folder = ROOT / 'tests/compiler/python_linking/dictionaries'
    assert run('build/ziran-compile', 'build', folder / 'main.py', '-o', image)[0] == 0
    ours = run('build/ziran-run', image)
    assert ours[1] == (folder / 'expected.txt').read_text(), ours

    def size(source):
        assert run('build/ziran-compile', 'build', source, '-o', image)[0] == 0, source
        return image.stat().st_size

    hello = size('examples/hello-window/main.py')
    assert hello < WINDOW, f'hello-window.py is {hello} bytes'
    # Packages can take the values of a plain view as they are, its functions too. A
    # float or a look at a value needs the boundary and the support code.
    view = (ROOT / 'tests/compiler/python_linking/window/card.py').read_text()
    assert size('tests/compiler/python_linking/window/card.py') < WINDOW
    program = Path(temp) / 'view.py'
    for old, new, plain in (('None, 7', 'props(onClick=lambda e: None), 7', True),
                            ('None, "a"', 'None, f"a{1}"', True),
                            ('padding=20', 'padding=20.5', False),
                            ('None, "a"', 'None, base.color', False),
                            ('props(padding=20)', 'props(**{"padding": 20})', False),
                            ('card("one", "x")', 'card("one")', False)):
        assert old in view
        program.write_text(view.replace(old, new))
        assert (size(program) < WINDOW) == plain, new
    # State, handlers, lists and texts stay plain while every type is known.
    press = 'lambda event: set_count(count + 1)'
    change = 'lambda event: set_text(event.target.value)'
    for name, changes in {
            'counter': (('set_count(count + 1)', 'set_count("a" if count + 1 == 3 else 1)'),
                        ('set_count(count + 1)', 'set_count(event)'), (press, 'set_count'), ('count + 1', 'count / 1'),
                        ('{count}', '{count:3}'), ('useState(0)', 'useState(0.5)')),
            'list': (('"three"', '3.5'), ('"three"', 'None'), ('index / 2', 'index / -2'), ('rows.append', 'rows.insert')),
            'field': ((change, 'lambda event: set_text(event.target)'), (change, 'lambda event: set_text(event.key)'),
                      ('"input", props(', '"input", props(type="checkbox", '), ('"input"', '"select"'),
                      ('len(text)', 'len([text][0])'))}.items():
        view = (ROOT / f'tests/compiler/python_linking/window/{name}.py').read_text()
        for old, new in changes:
            assert old in view, old
            program.write_text(view.replace(old, new))
            assert size(program) > 100_000, new
    # Real windows, as bytes. A smaller number belongs here as soon as it is reached.
    for name, limit in (('counter', 60_000), ('field', 60_000), ('list', 50_000)):
        actual = size(f'tests/compiler/python_linking/window/{name}.py')
        assert actual < limit, f'{name}.py is {actual} bytes'
print(f'PASS Python links what a program reaches; hello-window.py is {hello} bytes')
