#!/usr/bin/env python3
"""A build whose header changes while it compiles never mixes two versions."""
import importlib.util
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
    cache.native(folder / 'cache', [[compiler, *sources, '-o', str(folder / 'program')], None])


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
