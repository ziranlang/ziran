#!/usr/bin/env python3
"""Builtin functions that are read without a call have the types TypeScript gives them.

Right programs print what Node prints. Wrong ones get tsc's codes at tsc's places."""
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
RIGHT = '''
const words = ["b", "a"], nums = [3, 1, 2];
const { slice, join, push, splice, includes, sort, toSorted, at } = nums;
const lens: number[] = [].map.call(words, (w: string) => w.length) as number[];
console.log(lens.join(), slice.call(nums, 1).join(), join.call(nums, "-"), push.call(nums, 9), nums.join());
const removed: number[] = splice.call(nums, 0, 1);
console.log(removed.join(), includes.call(nums, 9), at.call(nums, 0), sort.call(nums).join());
console.log(toSorted.call(nums, (a, b) => b - a).join(), ["1", "x"].map(Number).filter(Number.isInteger).join());
const from = Array.from, isArray = Array.isArray, x: unknown = [1];
if (isArray(x)) console.log(x.length, from("ab").join(), from([1, 2], (v) => v * 2).join());
const table = { cut: [].slice, chars: String.fromCharCode, up: String.prototype.toUpperCase };
console.log(table.chars(72, 73), typeof table.cut, table.up.call("up"), Array.prototype.slice.call("abc", 1).join());
console.log(String.fromCharCode.apply(null, nums.map((n) => n + 64)));
const bound = nums.push.bind(nums); bound(5, 6); console.log(nums.join(), typeof new Uint8Array(1).fill);
function each<T>(list: T[], visit: (this: T[], f: (v: T) => void) => void) { visit.call(list, (v) => console.log(v)); }
each(words, words.forEach);
interface HasMap { map(f: (x: number) => number): number[] }
interface Sized { length: number; push(...items: string[]): number; [index: number]: string }
const sized: Sized = ["a"], both: HasMap[] = [[1, 2], { map: (f) => [f(7)] }];
class Own { toFixed(d?: number) { return "own" + d; } }
function twice(list: HasMap) { return list.map((v) => v * 2).join(); }
function sum(list: { reduce(f: (a: number, b: number) => number, from: number): number }) { return list.reduce((a, b) => a + b, 0); }
function fixed(value: { toFixed(d?: number): string }) { return value.toFixed(1); }
function second(value: { charAt(i: number): string }) { return value.charAt(1); }
sized.push("b"); console.log(sized[1], sized.length, both.map(twice).join("|"), sum([1, 2, 3]), fixed(2), fixed(new Own()), second("xy"));
const later = Promise.resolve.bind(Promise); later(5).then((v) => console.log(v));
'''
WRONG = '''
const nums = [3, 1, 2], ro: readonly number[] = nums;
const a: string = nums.push;
const b = ro.push;
const c = ro.slice; const d: string = c.call(ro, 1);
nums.push.call(nums, "x"); String.fromCharCode.call(null, "x"); const e = String.fromCharCode; e("x");
const f = nums.nothing; const g = String.nothing; const h = Array.nothing;
const i: number = Array.isArray;
nums.splice.call(nums, "x"); const j: string = nums.indexOf.call(nums, 1);
function pair<U>(f: (v: number) => U, n: number): U[] { return [f(n)]; }
const r: string[] = pair.call(null, (v) => "x" + v, 2);
function two(a: number): string; function two(a: number, b: number): number;
function two(a: number, b?: number): any { return b ? b : "s"; }
two.call(null, 1); const k: string = two.call(null, 1, 2);
const l: { map(f: (v: string) => string): string[] } = [1]; const m: { mapp(): void } = [1];
const o: { push(...v: string[]): number } = [1]; const p: { push(v: number): number } = ro;
const q: { length: string } = [1]; const s: { [i: number]: string; join(): string } = [1];
const t: { size?: number; join(): string } = ["x"]; const u: { size?: number } = ["x"];
'''


def run(*args, cwd=None, check=True):
    return subprocess.run([str(a) for a in args], cwd=cwd, check=check, text=True, timeout=120, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT))).stdout


def main():
    ziran = ROOT / 'build/ziran-compile'
    tsc = [ROOT / 'node_modules/.bin/tsc', '--noEmit', '--strict', '--target', 'esnext', '--pretty', 'false']
    with tempfile.TemporaryDirectory(prefix='member-values-') as temp:
        right, wrong = Path(temp) / 'right.ts', Path(temp) / 'wrong.ts'
        right.write_text(RIGHT)
        wrong.write_text(WRONG)
        assert run(*tsc, right, cwd=temp) == ''
        node = run('node', '--experimental-transform-types', '--no-warnings', right)
        actual = run(ziran, 'run', right, check=False)
        assert actual == node, (node, actual)
        refused = run(*tsc, wrong, cwd=temp, check=False)
        expected = re.findall(r'^\S*wrong\.ts\((\d+),(\d+)\): error (TS\d+)', refused, re.M)
        found = re.findall(r'^\S*wrong\.ts:(\d+):(\d+): (TS\d+)', run(ziran, 'run', wrong, check=False), re.M)
        assert expected and found == expected, (expected, found)
    print('PASS types of builtin functions as values')


if __name__ == '__main__':
    main()
