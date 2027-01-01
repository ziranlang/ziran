#!/usr/bin/env python3
"""A build whose header changes while it compiles never mixes two versions."""
import importlib.util
import itertools
import os
from pathlib import Path
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
STEADY = ROOT / 'tools/build-steady.sh'
# Compiles one half, lets EDIT change the header, then compiles the other half.
BUILD = 'cat in/a.h > out; echo run >> runs; sh -c "$EDIT"; cat in/a.h >> out'


def steady(folder, command, edit=''):
    return subprocess.run(['sh', STEADY, 'out', 'in/a.h', '--', 'sh', '-c', command], cwd=folder,
                          env=dict(os.environ, EDIT=edit), capture_output=True, text=True)


def build(folder, edit):
    (folder / 'in').mkdir(parents=True)
    header = folder / 'in/a.h'
    header.write_text('1\n')
    os.utime(header, (1, 1))
    result = steady(folder, BUILD, edit)
    return result, (folder / 'out').read_text(), len((folder / 'runs').read_text().splitlines())


with tempfile.TemporaryDirectory(prefix='steady-') as temp:
    temp = Path(temp)
    started = time.time()
    result, text, runs = build(temp / 'quiet', 'sleep 0.5')
    assert (result.returncode, text, runs) == (0, '1\n1\n', 1), (result, text, runs)
    # The output is as old as the start, so make sees an edit after the last read.
    assert (temp / 'quiet/out').stat().st_mtime < started + 0.4
    result, text, runs = build(temp / 'once', 'test -e done || { sleep 0.05; echo 2 > in/a.h; }; : > done')
    assert (result.returncode, text, runs) == (0, '2\n2\n', 2), (result, text, runs)
    result, text, runs = build(temp / 'always', 'sleep 0.05; echo x >> in/a.h')
    assert result.returncode == 1 and runs == 3, (result, runs)
    assert result.stderr == 'sources changed during the build, run it again: in/a.h\n', result.stderr
    assert steady(temp / 'quiet', 'exit 7').returncode == 7
print('PASS builds start again when an input changes')


def shared(folder, command='cat in/a.h > "$1"; echo run >> runs; sleep 0.3', **more):
    """Start a build of the file "made". Its output has a name of its own, as in make."""
    output = f'.{next(names)}-made'
    return subprocess.Popen(['sh', STEADY, '--target', 'made', output, 'in/a.h', '--',
                             'sh', '-c', command, 'sh', output], cwd=folder, text=True,
                            env={**os.environ, 'MAKEFLAGS': '', **more},
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def finish(*builds):
    results = [(*build.communicate(timeout=30), build.returncode) for build in builds]
    return [(status, errors) for _, errors, status in results]


names = itertools.count()
with tempfile.TemporaryDirectory(prefix='steady-') as temp:
    folder = Path(temp)
    (folder / 'in').mkdir()
    header, made, runs = folder / 'in/a.h', folder / 'made', folder / 'runs'
    header.write_text('1\n')
    os.utime(header, (1, 1))

    def count():
        return len(runs.read_text().splitlines())

    # Builds at once make the file once, and each of them succeeds.
    assert finish(*(shared(folder) for _ in range(8))) == [(0, '')] * 8
    assert (made.read_text(), count()) == ('1\n', 1)
    # The locale of a build does not matter.
    assert finish(shared(folder, LC_ALL='C')) == [(0, '')] and count() == 1
    first = made.stat()
    # A changed input is built again, even while others wait for the old one.
    slow = shared(folder, MAKEFLAGS='B')
    while count() < 2:
        time.sleep(0.01)
    header.write_text('2\n')
    assert finish(slow, *(shared(folder) for _ in range(4))) == [(0, '')] * 5
    assert (made.read_text(), count()) == ('2\n', 3)
    assert made.stat().st_ino != first.st_ino
    # Another command, a lost or replaced file and make -B are never served the old one.
    other = 'echo other > "$1"; echo run >> runs'
    assert finish(shared(folder, other)) == [(0, '')]
    assert (made.read_text(), count()) == ('other\n', 4)
    assert finish(shared(folder)) == [(0, '')] and (made.read_text(), count()) == ('2\n', 5)
    made.unlink()
    assert finish(shared(folder)) == [(0, '')] and count() == 6
    made.write_text('foreign\n')
    assert finish(shared(folder)) == [(0, '')] and (made.read_text(), count()) == ('2\n', 7)
    assert finish(shared(folder, MAKEFLAGS='rsB -- A=1')) == [(0, '')] and count() == 8
    assert finish(shared(folder, MAKEFLAGS='rs -- A=B')) == [(0, '')] and count() == 8
    # A failed or empty build keeps the file, reports its status and frees the lock.
    header.write_text('3\n')
    assert finish(shared(folder, 'echo broken > "$1"; exit 7')) == [(7, '')]
    assert finish(shared(folder, ': > "$1"')) == [(1, 'made: the build wrote no data\n')]
    assert made.read_text() == '2\n'
    # So does one that is killed, although its compiler still runs.
    killed = shared(folder, 'sleep 5')
    time.sleep(0.3)
    killed.kill()
    killed.wait()
    assert finish(shared(folder)) == [(0, '')] and (made.read_text(), count()) == ('3\n', 9)
    left = [path.name for path in folder.glob('.*-made')]
    assert len(left) <= 1, left  # Only the killed build could not remove its own.
print('PASS simultaneous builds of one file share it only while it is current')

spec = importlib.util.spec_from_file_location('compiler_cache', ROOT / 'tools/compiler-cache.py')
cache = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cache)


def archives(folder, edits, use):
    """Compile two units with one header, which changes before the second unit
    in the first EDITS builds."""
    folder.mkdir()
    header, runs = folder / 'size.h', folder / 'runs'
    header.write_text('#define SIZE 1\n')
    os.utime(header, (1, 1))
    (folder / 'main.c').write_text('#include "size.h"\nint other(void);\n'
                                   'int main(void) { return SIZE * 10 + other(); }\n')
    (folder / 'other.c').write_text('#include "size.h"\nint other(void) { return SIZE; }\n')
    compiler = folder / 'cc'
    compiler.write_text(f"""#!/bin/sh
case " $* " in *other.c*)
  echo run >> {runs}
  if [ "$(wc -l < {runs})" -le {edits} ]; then
    sleep 0.05
    echo "#define SIZE $(($(wc -l < {runs}) + 1))" > {header}
  fi
esac
exec cc "$@"
""")
    compiler.chmod(0o755)
    sources = [str(folder / 'main.c'), str(folder / 'other.c')]
    try:
        use(folder, str(compiler), sources)
    except SystemExit as error:
        assert 'sources changed during the build, run it again' in str(error) and 'size.h' in str(error)
        return None, len(runs.read_text().splitlines())
    status = subprocess.run([folder / 'program']).returncode
    return status, len(runs.read_text().splitlines())


def archive(folder, compiler, sources):
    cache.build(folder / 'cache', str(folder / 'program'), [compiler], sources, None)


def program(folder, compiler, sources):
    cache.native(folder / 'cache', [[compiler, *sources, '-o', str(folder / 'program')], None], folder)


os.environ['ZIRAN_BUILD_JOBS'] = '1'
with tempfile.TemporaryDirectory(prefix='steady-') as temp:
    temp = Path(temp)
    assert archives(temp / 'quiet', 0, archive) == (11, 1)
    assert archives(temp / 'once', 1, archive) == (22, 2)
    assert archives(temp / 'always', 9, archive) == (None, 3)
    assert archives(temp / 'program', 0, program)[0] == 11
    assert archives(temp / 'edited', 1, program)[0] == 22
    assert archives(temp / 'edits', 99, program)[0] is None
print('PASS the compiler cache never links units of two versions of a header')
