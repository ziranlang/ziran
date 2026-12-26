#!/usr/bin/env python3
"""The entries that `new Map`, `new Set` and their like take, against tsc and Node.

Every line of collection_types.txt has `ok` or the error of tsc, and a program. Those that
tsc takes must compile and print what Node prints; the others must be refused.

    python3 tests/compiler/collection_types.py [--tsc]

--tsc also asks tsc whether the list itself is right.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT))
START = 'const c = Date.now() > 0;\n'
TSC = [ROOT / 'node_modules/.bin/tsc', '--noEmit', '--strict', '--ignoreConfig', '--target', 'esnext',
       '--lib', 'esnext,dom', '--pretty', 'false']


def run(*command):
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, env=ENV, timeout=300)


def errors(command, source, programs):
    """The lines with an error: each program is a block of its own on a line of its own."""
    source.write_text(START + '\n'.join('{ %s }' % program for program in programs) + '\nexport {};\n')
    result = run(*command, source)
    found = {int(line) - 2 for line in re.findall(r'\.ts[:(](\d+)[:,]\d+\)?: (?:error )?TS', result.stdout + result.stderr)}
    if bool(found) != bool(result.returncode):
        sys.exit(f'FAIL collection_types: {(result.stdout + result.stderr)[:600]}')
    return found


def main():
    lines = [line.split('\t') for line in Path(__file__).with_suffix('.txt').read_text().splitlines()]
    good = [program for answer, program in lines if answer == 'ok']
    bad = [program for answer, program in lines if answer != 'ok']
    failed = []
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
        source, image = Path(folder) / 'main.ts', Path(folder) / 'main.zx'
        checkers = [[ROOT / 'build/ziran-compile', 'check']] + ([TSC] if '--tsc' in sys.argv[1:] else [])
        for command in checkers:
            name = Path(command[0]).name
            # Ziran stops at the first of these errors, so each program is a file of its own.
            failed += [f'{name} takes {program}' for program in bad if not errors(command, source, [program])]
            for n in sorted(errors(command, source, good)):
                failed.append(f'{name} refuses {good[n]}')
        if not failed:
            built = run(ROOT / 'build/ziran-compile', 'build', source, '-o', image)
            if built.returncode:
                sys.exit(f'FAIL collection_types: {built.stderr[:600]}')
            ours = run(ROOT / 'build/ziran-run', image)
            node = run('node', '--experimental-transform-types', '--no-warnings', source)
            if ours.stdout != node.stdout or ours.returncode or node.returncode:
                pairs = zip(ours.stdout.splitlines(), node.stdout.splitlines())
                failed.append('the output differs: ' + str(next((p for p in pairs if p[0] != p[1]), ours.stderr[:300])))
    if failed:
        sys.exit('\n'.join(failed) + f'\nFAIL collection_types: {len(failed)} of {len(lines)}')
    print(f'PASS collection_types: {len(good)} programs run as in Node, {len(bad)} refused')


if __name__ == '__main__':
    main()
