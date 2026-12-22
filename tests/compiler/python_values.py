#!/usr/bin/env python3
"""Python values and operators behave as in CPython, in the language and in C packages.

expected.txt holds CPython's answers. After changing a program, run this file with
--refresh, using a Python that has numpy. known.txt names the cases that still differ."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = ROOT / 'tests/compiler/python_values'
EXPECTED = CASES / 'expected.txt'


def run(*args):
    return subprocess.check_output([str(a) for a in args], cwd=ROOT, text=True, timeout=900,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def results(name, *args):
    """{'program: case': answer} for one program."""
    return {f'{name}: {case}': answer for case, answer in
            (line.split(' => ', 1) for line in run(*args).splitlines())}


def refresh():
    lines = []
    for source in sorted(CASES.glob('*.py')):
        answers = results(source.stem, sys.executable, '-I', '-W', 'ignore', source)
        lines += [f'{case} => {answer}\n' for case, answer in answers.items()]
    EXPECTED.write_text(''.join(lines))
    print(f'{len(lines)} answers written.')


def main():
    expected = dict(line.split(' => ', 1) for line in EXPECTED.read_text().splitlines())
    known = set((CASES / 'known.txt').read_text().splitlines())
    seen, failures = set(), []
    with tempfile.TemporaryDirectory(prefix='python-values-') as temp:

        def answers(source):
            image, native = Path(temp) / f'{source.stem}.zx', Path(temp) / source.stem
            run('build/ziran-compile', 'build', source, '--target', 'zx', '-o', image)
            run('build/ziran-compile', 'build', image, '--target', 'native', '-o', native)
            return [results(source.stem, *runner)
                    for runner in (['build/ziran-run', image], [native])]

        programs = sorted(CASES.glob('*.py'))
        with ThreadPoolExecutor(4) as pool:
            for source, runs in zip(programs, pool.map(answers, programs)):
                cases = {c for c in expected if c.startswith(source.stem + ': ')}
                for actual in runs:
                    for case in sorted(cases | set(actual)):
                        if actual.get(case) == expected.get(case):
                            continue
                        seen.add(case)
                        if case not in known:
                            failures.append(f'{case}: {actual.get(case)}, '
                                            f'CPython has {expected.get(case)}')
    for case in sorted(known - seen):
        print(f'NOW PASSES: {case}. Remove it from known.txt')
    if failures:
        raise AssertionError('\n'.join(failures))
    print(f'{len(expected) - len(seen)} of {len(expected)} cases match CPython, '
          f'{len(seen)} known differences.')


if __name__ == '__main__':
    refresh() if sys.argv[1:] == ['--refresh'] else main()
