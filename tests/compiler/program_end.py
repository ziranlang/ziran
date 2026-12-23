#!/usr/bin/env python3
"""A finished program ends like `ziran run`: same output, errors and exit status."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import resource
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ROOT / 'tests/compiler/program_end'
COMPILER = ROOT / 'build/ziran-compile'
# The expected output and exit status of every program.
CASES = {
    'timers.ts': ('start tick 1 tick 2 tick 3 end first microtask nested', 0),
    'timers.js': ('start early late', 0),
    'late_error.ts': ('start', 1),
    'rejected.ts': ('start', 1),
    'rejected.js': ('start', 1),
    'unhandled.ts': ('start', 1),
    'exit.ts': ('start', 7),
    'exit_code.ts': ('late', 4),
    'coroutine.lua': ('one', 1),
    'awaited.py': ('start 3 caught bad after', 0),
    'rejected.py': ('start', 1),
    # tasks.txt is what CPython 3.13 prints.
    'tasks.py': (' '.join((PROGRAMS / 'tasks.txt').read_text().split()), 0),
    # waiting.txt too: locks, events, queues, timeouts and task groups.
    'waiting.py': (' '.join((PROGRAMS / 'waiting.txt').read_text().split()), 0),
    'finished.py': ('[1, 2]', 0),
    # Nothing is left that could continue the main program, or only a forgotten one.
    'stuck.ts': ('start', 1),
    'stuck.py': ('start', 1),
    'forgotten.ts': ('start end', 0),
}


def run(*command):
    done = subprocess.run([str(c) for c in command], cwd=ROOT, text=True, capture_output=True,
                          timeout=300, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    return done.stdout, done.stderr, done.returncode


def without_module_lines(done):
    """Only `ziran run` knows the lines of C modules."""
    stdout, stderr, status = done
    return stdout, re.sub(r'(package://\S+?\.c)(?::\d+)?: in (\w+)( \(ZX function \d+\))?', r'\1 \2', stderr), status


def build(name, directory):
    program = Path(directory) / name.replace('.', '-')
    stdout, stderr, status = run(COMPILER, 'build', PROGRAMS / name, '--target', 'native', '-o', program)
    assert not status, f'{name}: {stdout}{stderr}'
    return program


def main():
    with tempfile.TemporaryDirectory(prefix='program-end-') as temp:
        names = [*CASES, 'idle.ts', 'fetch.ts']
        with ThreadPoolExecutor(4) as workers:
            programs = dict(zip(names, workers.map(lambda name: build(name, temp), names)))
        for name, (output, status) in CASES.items():
            finished = run(programs[name])
            assert (' '.join(finished[0].split()), finished[2]) == (output, status), (name, finished)
            assert bool(finished[1]) == (status == 1), (name, finished)
            interpreted = run(COMPILER, 'run', PROGRAMS / name)
            assert without_module_lines(finished) == without_module_lines(interpreted), (
                name, finished, interpreted)

        before = resource.getrusage(resource.RUSAGE_CHILDREN)
        assert run(programs['idle.ts']) == ('end\n', '', 0)
        after = resource.getrusage(resource.RUSAGE_CHILDREN)
        assert after.ru_nvcsw - before.ru_nvcsw < 50, 'the program woke up while it waited for a timer'

        # Only the runner has a document, also for a program that names nothing else.
        page = run(COMPILER, 'run', PROGRAMS / 'document.ts')
        assert page == (
            'A B\ntrue function\n1 string\n2 11-2-3 TypeError: property access requires an object\n'
            '1 2\n5 true true\nError: eTypeError: t [object Array Iterator]\n'
            'function\nobject\nfunction\nAbortError\n', '', 0), page

        _, error, status = run(programs['fetch.ts'])
        assert status == 1 and 'ziran/http/text' in error, error
    print('PASS program end, native as interpreted')


if __name__ == '__main__':
    main()
