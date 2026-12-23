#!/usr/bin/env python3
"""Calls with a variable that a condition or a write has given a narrower type.

`if (typeof v === "string") f(v)` must choose the overload and the type arguments of f with
a string, whatever v is declared as. Every line of known_arguments.txt has `ok` or the
error of tsc, and statements that use what START declares.

    python3 tests/compiler/known_arguments.py [--tsc]

--tsc also asks tsc whether the list itself is right.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
START = '''declare const c: boolean, v: string | number | null, x: string | number[] | null;
declare const l: { v: unknown }[], w: { v?: unknown }, d: { t: 1; v: string } | { t: 2; v: number };
declare class C { c: number } declare const i: C | Date;
declare function run(f: () => void): void; declare function g<T>(x: T): T;
declare function f(a: string, b?: string): 1; declare function f(a: number[], b?: number): 2;
declare function h(a: { v: string }): 1; declare function h(a: { v: number }): 2;
declare function m(a: C): 1; declare function m(a: string): 2;
'''


def main():
    lines = [line.split('\t') for line in Path(__file__).with_suffix('.txt').read_text().splitlines()]
    program = START + '\n'.join('function test%d() { %s }' % (n, body) for n, (_, body) in enumerate(lines)) + '\nexport {};\n'
    checkers = {'ziran': [ROOT / 'build/ziran-compile', 'check']}
    if '--tsc' in sys.argv[1:]:
        checkers['tsc'] = [ROOT / 'node_modules/.bin/tsc', '--noEmit', '--strict', '--ignoreConfig', '--target', 'esnext', '--types', '']
    failed = 0
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
        source = Path(folder) / 'main.ts'
        source.write_text(program)
        for name, command in checkers.items():
            result = subprocess.run([*command, source], capture_output=True, text=True, timeout=120,
                                    env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
            found = {}
            for line, code in re.findall(r'\.ts[:(](\d+)[:,]\d+\)?: (?:error )?(TS\d+)', result.stdout + result.stderr):
                found.setdefault(int(line) - 1 - START.count('\n'), set()).add(code)
            if result.returncode < 0 or bool(result.returncode) != bool(found) or (found and min(found) < 0):
                sys.exit(f'FAIL known_arguments: {(result.stdout + result.stderr)[:600]}')
            for n, (answer, body) in enumerate(lines):
                expected = set() if answer == 'ok' else {answer}
                if found.get(n, set()) != expected:
                    failed += 1
                    print(f'{name}: {answer} expected, not {sorted(found.get(n, []))}: {body}')
    if failed:
        sys.exit(f'FAIL known_arguments: {failed} of {len(lines)}')
    print(f'PASS known_arguments: {len(lines)} calls as in tsc')


if __name__ == '__main__':
    main()
