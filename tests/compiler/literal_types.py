#!/usr/bin/env python3
"""The types of declarations without an annotation, against the types that tsc gives them.

A literal written in a program widens in a place that can change: `let a = "x"` holds any
string. One that comes from a declared type stays: `let b = settings.mode` keeps the modes.
Every line of literal_types.txt has a type and a declaration of `y`. The program must be
allowed to read `y` as that type and to assign a value of that type to it, and not to read
it as `never`, as it could if it were `any`.

    python3 tests/compiler/literal_types.py [--tsc]

--tsc also asks tsc whether the list itself is right.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
START = '''type K = "u" | "v"; enum E { A = "a", B = "b" }
namespace Merged { export class Point {} } enum Merged { Red, Blue }
namespace Palette { export enum Color { Red = "r", Blue = "b" } }
namespace Palette { export enum Color { Green = "g" } }
declare const c: boolean, k: K, q: K | null, s: string, o: { kind: K }, list: K[];
declare function f(): K; declare function id<T>(x: T): T; declare function first<T>(x: T[]): T;
const cst = { mode: "on", list: ["a", "b"] } as const;
'''


def program(lines, never):
    """One function for each declaration, after the shared declarations."""
    uses = 'function no(): never { return y; }' if never else 'function read(): %s { return y; } function write(v: %s) { y = v; }'
    body = [f'function test{n}(): void {{ {declaration} {uses if never else uses % (kind, kind)} }}'
            for n, (kind, declaration) in enumerate(lines)]
    return START + '\n'.join(body) + '\nexport {};\n'


def refused(command, folder, lines, never):
    """The numbers of the declarations whose line has an error."""
    source = folder / 'main.ts'
    source.write_text(program(lines, never))
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    result = subprocess.run([*command, str(source)], capture_output=True, text=True, env=env, timeout=300)
    text = result.stdout + result.stderr
    if result.returncode < 0:
        sys.exit(f'FAIL literal_types: stopped with signal {-result.returncode}')
    found = {int(n) - 1 - START.count('\n') for n in re.findall(r'main\.ts[:(](\d+)[:,]', text)}
    if bool(found) != bool(result.returncode) or (found and min(found) < 0):
        sys.exit(f'FAIL literal_types: {text[:600]}')
    return found


def many_returns(folder):
    """Joining the results of many branches must not take longer with each of them: this
    takes well under a second on an idle computer, and never ended when it did."""
    values = ['"r%d"', '{ k: "a", n: %d }', '[%d]', 'k', '() => %d', 'null', '"same"']
    returns = [values[n % len(values)].replace('%d', str(n)) for n in range(3000)]
    source = folder / 'returns.ts'
    source.write_text('const k: "u" | "v" = Date.now() ? "u" : "v";\nfunction f(n: number) {\n'
                      + ''.join(f'  if (n === {n}) return {value};\n' for n, value in enumerate(returns))
                      + '  return "end";\n}\nconsole.log(typeof f(3));\n')
    try:
        result = subprocess.run([ROOT / 'build/ziran-compile', 'check', source], capture_output=True, text=True,
                                env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), timeout=30)
    except subprocess.TimeoutExpired:
        sys.exit('FAIL literal_types: a function with 3,000 returns takes more than 30 seconds')
    if result.returncode:
        sys.exit(f'FAIL literal_types: {result.stderr[:600]}')


def main():
    lines = [line.split('\t') for line in (Path(__file__).with_suffix('.txt')).read_text().splitlines() if line]
    checkers = {'ziran': [ROOT / 'build/ziran-compile', 'check']}
    if '--tsc' in sys.argv[1:]:
        checkers['tsc'] = ['node', ROOT / 'node_modules/typescript-reference/lib/tsc.js', '--noEmit', '--strict', '--ignoreConfig', '--target', 'esnext', '--types', '']
    failed = 0
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
        for name, command in checkers.items():
            wrong = refused(command, Path(folder), lines, 0)
            loose = set(range(len(lines))) - refused(command, Path(folder), lines, 1)
            for n in sorted(wrong | loose):
                print(f'{name}: {lines[n][1]} should be {lines[n][0]}' + (', and is any' if n in loose else ''))
            failed += len(wrong | loose)
        many_returns(Path(folder))
    if failed:
        sys.exit(f'FAIL literal_types: {failed} of {len(lines)} declarations')
    print(f'PASS literal_types: {len(lines)} declarations, and a function with 3,000 returns')


if __name__ == '__main__':
    main()
