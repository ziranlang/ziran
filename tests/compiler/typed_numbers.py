#!/usr/bin/env python3
"""TypeScript functions over numbers compile to typed machine code.

One value of unknown type keeps a whole function on the slower route, where
every register lives in memory. This names the functions that must stay on the
typed one, and those whose loops must run on 32-bit integers without a single
operation on doubles. It compares what the program prints with Node, interpreted
and native."""
import json
import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMPILER = os.environ.get('ZIRAN_COMPILER', str(ROOT / 'build' / 'ziran-compile'))
TYPED = ('fib', 'even', 'odd', 'floats', 'words', 'hash', 'unsigned')
INTEGER = ('counted', 'remainders', 'backwards')
SOURCE = """
function fib(n: number): number { return n < 2 ? n : fib(n - 1) + fib(n - 2); }
function even(n: number): boolean { return n === 0 ? true : odd(n - 1); }
function odd(n: number): boolean { return n === 0 ? false : even(n - 1); }
function floats(n: number): number { let h = 1; for (let i = 0; i < n; i++) h = h * 0.5 + i; return h; }
function words(n: number): number { let h = 1; for (let i = 0; i < n; i++) h = (h + i * 3) | 0; return h; }
function hash(n: number): number {
  let h = 2166136261 | 0;
  for (let i = 0; i < n; i++) { h ^= i & 255; h = (h << 13) | (h >>> 19); }
  return h >>> 0;
}
function unsigned(x: number): number { return ~x + (x >> 1) + (x >>> 28) + (x & 0xff0000); }
function counted(): number { let h = 1; for (let i = 0; i < 100000; i++) h = (h + i * 3) | 0; return h; }
function remainders(): number {
  let h = 0;
  for (let i = 0; i < 100000; i++) h = (h + i % 26 + Math.floor(i / 7)) | 0;
  return h;
}
function backwards(): number { let h = 0; for (let i = 90000; i >= 0; i -= 2) h ^= i * 5 - 1; return h; }
let replaced = function (n: number): number { return n + 1; };
function calls(n: number): number { return replaced(n); }
console.log(fib(20), even(101), odd(101), floats(40), words(100000), hash(1000));
console.log(counted(), remainders(), backwards());
for (const x of [0, -0, 1.9, -1.9, 2147483648, -2147483649, 4294967296.5, 2 ** 53 + 2, 1e300, NaN, Infinity]) {
  console.log(unsigned(x), x | 0, x ^ 5, x << 3, x >>> 0, ~x);
}
console.log(calls(1));
replaced = (n: number): number => n + 2;
console.log(calls(1));
"""


def run(*command):
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
    done = subprocess.run(list(map(str, command)), env=env, capture_output=True, text=True)
    if done.returncode:
        raise SystemExit(f'{" ".join(map(str, command))}\n{done.stdout}{done.stderr}')
    return done.stdout


with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    source, image = work / 'main.ts', work / 'main.zx'
    source.write_text(SOURCE)
    run(COMPILER, 'build', source, '-o', image)
    table = json.loads(run(COMPILER, 'inspect', image, '--details'))
    run(COMPILER, 'emit-native', image, '--functions-only', '-o', work / 'main.ll')
    bodies = dict(re.findall(r'^define internal \w+ @zx_t(\d+)\((.*?)^}',
                             (work / 'main.ll').read_text(), re.M | re.S))
    for index, function in enumerate(table['functionTable']):
        if function['module'] != table['root']:
            continue
        name = function['name']
        if name in TYPED + INTEGER:
            assert str(index) in bodies, f'{name} is not typed native code'
        if name in INTEGER:
            doubles = re.findall(r'\bf(?:add|sub|mul|div|rem|cmp) .*', bodies[str(index)])
            assert not doubles, f'{name} works on doubles: {doubles[0]}'
    run(COMPILER, 'build', source, '--target', 'native', '-o', work / 'main')
    expected = run('node', '--experimental-transform-types', '--no-warnings', source)
    assert run(ROOT / 'build' / 'ziran-run', image) == expected
    assert run(work / 'main') == expected
print(f'PASS {len(TYPED + INTEGER)} functions are typed native code, {len(INTEGER)} of them '
      'only on integers, with the same results as Node')

# A C function that calls into the managed part of the library is typed itself, and its
# C caller calls it directly.
with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    source, image = work / 'direct.c', work / 'direct.zx'
    source.write_text(r'''#include <stdio.h>
static int show(int value) { printf("%d\n", value); return value + 1; }
int main(void) { return show(41) != 42; }
''')
    run(COMPILER, 'build', source, '--target', 'zx', '-o', image)
    table = json.loads(run(COMPILER, 'inspect', image, '--details'))
    target = next(i for i, f in enumerate(table['functionTable']) if f['name'] == 'show')
    run(COMPILER, 'emit-native', image, '--functions-only', '-o', work / 'direct.ll')
    ir = (work / 'direct.ll').read_text()
    body = ir.split(f'define internal i32 @zx_t{target}(', 1)[1].split('\n}', 1)[0]
    assert '@zx_op_' not in body and '%regs' not in body, body
    assert re.search(rf'= call i32 @zx_t{target}\(', ir)
    run(COMPILER, 'build', source, '--target', 'native', '-o', work / 'direct')
    assert run(ROOT / 'build' / 'ziran-run', image) == run(work / 'direct') == '41\n'
print('PASS typed C calls to a function that prints')

# Each branch and the join need their own descriptor. Reuse it for the other
# accesses in the block, including a load after printf can change memory.
with tempfile.TemporaryDirectory() as directory:
    work = Path(directory)
    source, image = work / 'access.c', work / 'access.zx'
    source.write_text(r'''#include <stdio.h>
#include <stdlib.h>
#include <zx.h>
static int update(zx_value name, int *p, int flag) {
    if (!name) return 0;
    if (flag) { p[1] = p[0] + 1; p[2] = p[1] + 1; }
    else { p[1] = p[0] - 1; p[2] = p[1] - 1; }
    printf("%d %d %d\n", p[0], p[1], p[2]);
    return p[2];
}
int main(void) {
    int *p = malloc(3 * sizeof(int));
    p[0] = 4;
    int x = update(zx(1), p, 1), y = update(zx(2), p, 0);
    free(p);
    return x + y != 8;
}
''')
    run(COMPILER, 'build', source, '--target', 'zx', '-o', image)
    run(COMPILER, 'emit-native', image, '--functions-only', '-o', work / 'access.ll')
    ir = (work / 'access.ll').read_text()
    table = json.loads(run(COMPILER, 'inspect', image, '--details'))
    target = next(i for i, f in enumerate(table['functionTable']) if f['name'] == 'update')
    body = ir.split(f'define internal i32 @fn_zx_{target}(', 1)[1].split('\n}', 1)[0]
    loads = re.findall(r'%origin\d+ = load ptr, ptr %mem(\d+)', body)
    assert len(set(loads)) == 3 and all(loads.count(i) > 1 for i in set(loads)), loads
    run(COMPILER, 'build', source, '--target', 'native', '-o', work / 'access')
    assert run(ROOT / 'build' / 'ziran-run', image) == run(work / 'access') == '4 5 6\n4 3 2\n'
print('PASS managed C memory accesses across branches and a call')
