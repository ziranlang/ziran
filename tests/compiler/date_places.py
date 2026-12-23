#!/usr/bin/env python3
"""Dates in every language with a language library, and still right without one."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCES = ROOT / 'tests/compiler/date_places'
# What a computer without a language library writes differently.
WITHOUT = ['fr 2/3/2024',
           'Intl TypeError: this computer has no locale data (on Linux: ICU 68 or later)']


def run(*command, **more):
    done = subprocess.run([str(c) for c in command], cwd=ROOT, text=True, capture_output=True,
                          timeout=300, env={**os.environ, 'ZIRAN_ROOT': str(ROOT),
                                            'TZ': 'America/New_York', **more})
    assert done.returncode == 0, (command, done.stdout[-800:], done.stderr[-1500:])
    return done.stdout.splitlines()


def main():
    with tempfile.TemporaryDirectory(prefix='zx-dates-') as folder:
        work = Path(folder)
        run('cc', '-shared', '-fPIC', SOURCES / 'no_icu.c', '-o', work / 'no_icu.so')
        source = SOURCES / 'dates.mjs'
        run(ROOT / 'build/ziran-compile', 'build', source, '-o', work / 'dates.zx')
        run(ROOT / 'build/ziran-compile', 'build', source, '-o', work / 'dates', '--target',
            'native')
        expected = run('node', source)
        without = expected[:-3] + WITHOUT + expected[-1:]
        for program in ((ROOT / 'build/ziran-run', work / 'dates.zx'), (work / 'dates',)):
            assert run(*program) == expected
            shown = run(*program, LD_PRELOAD=str(work / 'no_icu.so'))
            assert shown == without, shown
    print('PASS dates with and without a language library')


if __name__ == '__main__':
    main()
