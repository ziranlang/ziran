#!/usr/bin/env python3
"""TypeScript functions over numbers compile to typed machine code.

One value of unknown type keeps a whole function on the slower route, where
every register lives in memory. This names the functions that must stay on the
typed one, and compares what the program prints with Node, interpreted and
native."""
import json
import os
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build' / 'ziran-compile'
TYPED = ('fib', 'even', 'odd', 'floats', 'words', 'hash', 'unsigned')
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
let replaced = function (n: number): number { return n + 1; };
function calls(n: number): number { return replaced(n); }
console.log(fib(20), even(101), odd(101), floats(40), words(100000), hash(1000));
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
    bodies = set(re.findall(r'^define internal \w+ @zx_t(\d+)\(',
                            (work / 'main.ll').read_text(), re.M))
    for index, function in enumerate(table['functionTable']):
        if function['module'] == table['root'] and function['name'] in TYPED:
            assert str(index) in bodies, f'{function["name"]} is not typed native code'
    run(COMPILER, 'build', source, '--target', 'native', '-o', work / 'main')
    expected = run('node', '--experimental-transform-types', '--no-warnings', source)
    assert run(ROOT / 'build' / 'ziran-run', image) == expected
    assert run(work / 'main') == expected
print(f'PASS {len(TYPED)} functions are typed native code, with the same results as Node')
