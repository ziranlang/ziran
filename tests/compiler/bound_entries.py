#!/usr/bin/env python3
"""Bound-entry direct-call proof: conditional, aliasing and reassignment writes
must never produce a direct call to a function the slot value does not name.

tests/compiler/bound_entries.c pins the IR contract: only straight-line
CLOSURE;GLOBAL_SET pairs whose store dominates the final return are admitted,
so recorded entries stay unconditional and dominating. This file pins the
observable behavior end to end: straight-line, alias and reassign declarations
compile and run correctly, a conditional declaration keeps dynamic dispatch
(calling before assignment throws), and Lua shapes stay valid images."""
from decimal import Decimal
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'
RUNTIME = ROOT / 'build/ziran-run'

LIB = '''export function choose(n: number): number {
  return n;
}
'''

STRAIGHT = '''import { choose } from "./lib.ts";
export function main(): number {
  return choose(5);
}
'''

ALIAS = '''import { choose } from "./lib.ts";
export const g = choose;
export function main(): number {
  return g(10);
}
'''

REASSIGN = '''import { choose } from "./lib.ts";
let f = choose;
f = function (n: number): number {
  return n + 1;
};
export function main(): number {
  return f(5);
}
'''

COND = '''import { choose } from "./lib.ts";
export let pick: (n: number) => number;
const flag: boolean = false;
if (flag) {
  pick = function (n: number): number { return n + 1; };
}
'''

COND_TRUE = '''import { choose } from "./lib.ts";
export let pick: (n: number) => number;
const flag: boolean = true;
if (flag) {
  pick = function (n: number): number { return n + 1; };
}
'''

USE = '''import {{ {fn} }} from "./{module}.ts";
export function main(): number {{
  return {fn}({n});
}}
'''


def encode(source, image):
    subprocess.run([str(COMPILER), 'encode', str(source), '-o', str(image)],
                   cwd=ROOT, env={**os.environ, 'ZIRAN_ROOT': str(ROOT)}, check=True, timeout=300)


def call(image):
    return subprocess.run([str(RUNTIME), '--call', 'main', '[]', str(image)],
                          capture_output=True, text=True, timeout=300)


def check_number(result, name, expected):
    assert result.returncode == 0, (name, result.stderr)
    value = json.loads(result.stdout, parse_float=Decimal, parse_int=Decimal)
    assert isinstance(value, Decimal) and value == expected, (name, result.stdout)


def main():
    with tempfile.TemporaryDirectory(prefix='bound-entries-') as directory:
        work = Path(directory)
        (work / 'lib.ts').write_text(LIB)
        (work / 'cond.ts').write_text(COND)
        (work / 'cond_true.ts').write_text(COND_TRUE)

        for name, text, expected in (
                ('use_straight', STRAIGHT, 5),
                ('use_alias', ALIAS, 10),
                ('use_reassign', REASSIGN, 6)):
            source = work / f'{name}.ts'
            source.write_text(text)
            image = work / f'{name}.zx'
            encode(source, image)
            check_number(call(image), name, expected)

        for module, name, expected in (('cond', 'use_cond', None),
                                       ('cond_true', 'use_cond_true', 3)):
            source = work / (name + '.ts')
            source.write_text(
                USE.format(fn='pick', module=module,
                           n=3 if expected is None else 2))
            image = work / (name + '.zx')
            encode(source, image)
            result = call(image)
            if expected is None:
                assert result.returncode > 0 and 'not callable' in result.stderr, (
                    result.returncode, result.stdout, result.stderr)
            else:
                check_number(result, name, expected)

        for name, text in (
                ('straight.lua',
                 'local function choose(n) return n end\n'
                 'local m = { choose = choose }\n'
                 'return m\n'),
                ('alias.lua',
                 'local function choose(n) return n end\n'
                 'local g = choose\n'
                 'local m = { choose = g }\n'
                 'return m\n')):
            (work / name).write_text(text)
            encode(work / name, work / (name + '.zx'))
        print('PASS bound entries: straight, alias, reassign, conditional '
              'dispatch and Lua bail shapes stay correct end to end')


if __name__ == '__main__':
    main()
