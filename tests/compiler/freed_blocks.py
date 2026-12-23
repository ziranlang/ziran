#!/usr/bin/env python3
"""A big table is freed as soon as its block ends or its variable is cleared."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ROOT / 'tests/compiler/freed_blocks'
EXPECTED = ['fill true', 'clear true', 'branch true', 'file true']


def run(*command):
    done = subprocess.run([str(c) for c in command], cwd=ROOT, text=True, capture_output=True,
                          timeout=300, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    assert not done.returncode, done.stdout + done.stderr
    return done.stdout


def main():
    with tempfile.TemporaryDirectory(prefix='freed-blocks-') as temp:
        for source in sorted(PROGRAMS.glob('blocks.*')):
            image, program = Path(temp) / 'blocks.zx', Path(temp) / 'blocks'
            run(ROOT / 'build/ziran-compile', 'build', source, '-o', image)
            run(ROOT / 'build/ziran-compile', 'build', source, '--target', 'native', '-o', program)
            for kind, output in (('interpreted', run(ROOT / 'build/ziran-run', image)),
                                 ('native', run(program))):
                lines = [' '.join(line.split()) for line in output.splitlines()]
                assert lines == EXPECTED, f'{source.name} {kind}: {lines}'
    print('freed blocks: PASS')


if __name__ == '__main__':
    main()
