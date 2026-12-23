#!/usr/bin/env python3
"""Integers at the edges of 32 bits in loops against Node, as TypeScript and as
JavaScript, interpreted and as native binaries.

Native loops leave out checks where a comparison keeps a counter within bounds, and
check indexes such as `y * width + x` once before they start. The programs here count
over the ends of 32 bits, change counters after they were compared, compare with
numbers that are no integers, and use products that no array has room for.

    python3 tests/zx-image/loop_ranges.py [--seeds 3] [--seed N]
"""
import argparse
import random
import sys

from loop_shapes import SHOW, check

CASES = '''const list: any = []; for (let i = 0; i < 40; i++) list.push(i * 3 % 17);
const bytes = new Uint8Array(64), reals = new Float64Array(64), words = new Int32Array(8);
for (let i = 0; i < 64; i++) { bytes[i] = i * 7; reals[i] = i / 4; }
words.set([2147483647, -2147483648, 5, -1, 0, 7, 2147483640, -3]);
const at = (a: any, i: any): any => a[i];

function up(a: any, from: number, to: number, step: number): any { let n = 0, s = 0; for (let i = from; i < to; i += step) { n++; if (i >= 0 && i < a.length) s += a[i]; s = (s * 3 + i) % 1009; if (n > 50) return [n, s, i]; } return [n, s]; }
function upto(a: any, from: number, to: number): any { let n = 0, last = 0; for (let i = from; i <= to; i++) { n++; last = i; if (i >= 0 && i < a.length) last += a[i]; if (n > 30) break; } return [n, last]; }
function over(a: any, from: number, to: number): any { let n = 0, i = from; while (i <= to) { if (i < a.length && i >= 0) n += a[i]; i++; if (++n > 900) break; } return [n, i]; }
function down(a: any, from: number, to: number): any { let n = 0, last = 0; for (let i = from; i > to; i--) { n++; last = i; if (i >= 0 && i < a.length) last += a[i]; if (n > 30) break; } return [n, last]; }
function downto(a: any, from: number, to: number): any { let n = 0, last = 0; for (let i = from; i >= to; i -= 3) { n++; last = i; if (i >= 0 && i < a.length) last += a[i]; if (n > 30) break; } return [n, last]; }
function mirrored(a: any, from: number, to: number): any { let n = 0, i = from; for (; to > i; i++) { if (0 <= i && a.length > i) n += a[i]; if (++n > 900) break; } return [n, i]; }
function passed(a: any, n: number, by: number): any { let s = 0, i = n; while (true) { if (i < 7) { i += by; } else { i = i + 2147483600; } if (i >= 0 && i < a.length) s += a[i]; if (++s > 60) return [i, s]; if (i > 1e10) return [i, s]; } }
function reset(a: any, n: number, to: number): any { let s = 0, turns = 0; for (let i = 0; i < n; i++) { i = to; if (i >= 0 && i < a.length) s += a[i]; i = i + 1; if (++turns > 5) return [i, s]; } return [s, turns]; }
function negative(a: any, n: number): any { let s = 0, j = 0; for (let i = 0; i < n; i++) { const v = a[i]; j = v * 2; if (j >= 0 && j < 9) s += a[j]; i = i + j; if (++s > 200) break; } return [s, j]; }
function strides(a: any, n: number, w: number, k: number): any { let s = 0, t = 0; for (let i = 0; i < n; i++) { t = i * w + k; if (t >= 0 && t < a.length) s += a[t]; } return [s, t]; }
function squares(a: any, n: number, w: number, m: number): any { let s = 0, t = 0; for (let i = 0; i < n; i++) for (let j = 0; j < m; j++) { t = (i * w + j) * w + i; if (t >= 0 && t < a.length) s = (s * 3 + a[t]) % 1009; } return [s, t]; }
function again(a: any, from: number, to: number): any { let n = 0, i = from; for (; i < to; i++) { if (i >= 0 && i < a.length) n += a[i]; i = i + 1; i = i + 1; if (++n > 900) break; } return [n, i]; }
function under(a: any, from: number, to: number): any { let n = 0, i = from; while (to > i) { i = i - 1; if (i >= 0 && i < a.length) n += a[i]; if (++n > 90) break; } return [n, i]; }
function below(a: any, from: number, to: number): any { let n = 0, i = from; while (to > i) { i = i - 1; if (i >= 0 && i < a.length) n += a[i]; if (to >= 0 && to < a.length) n += a[to]; if (++n > 90) break; } return [n, i]; }
function jumps(a: any, from: number): any { let n = 0, i = from; while (n < 20) { if (i < 7) { i = i + 1; } else { i = i + 2147483600; } if (i >= 0 && i < a.length) n += a[i]; n++; if (i > 1e12) break; } return [n, i]; }
function earlier(a: any, from: number, by: number): any { let n = 0, t = from, x = 0; while (n < 20) { const i = t; t = t - 100; if (t < 5) { x = i + 2147483600; } else { x = i; } if (x >= 0 && x < a.length) n += a[x]; n++; t = t + by; } return [n, x, t]; }
function runaway(a: any, n: number, w: number): any { let s = 0, c = 0; for (let j = 0; j < n; j -= 2147483) { const t = j * w; if (t >= 0 && t < a.length) s += a[t]; s = (s + t % 1009) % 100003; if (++c > 990) break; } return [s, c]; }
function masked(a: any, n: number, w: number): any { let s = 0, c = 0; for (let j = 0; j < n; j -= 2147483) { const t = j * w + 1; if (t >= 0 && t < a.length) s += a[t]; s += t & 1023; if (++c > 990) break; } return s; }
function rounded(n: number, w: number): number { let s = 0, c = 0; for (let j = 0; j < n; j -= 2147483) { const t = j * w + 1; if (t >= 0 && t < 64) s += reals[t]; s = (s + t % 1009) % 100003; if (++c > 990) break; } return s; }
function lengths(a: any, n: number): any { let s = 0, i = 0, t = 0; while (s < n) { t = i - 2147483640; if (t >= 0 && t < 64) s += reals[t]; i = a[s].length; s++; } return [s, i, t]; }
function chosen(a: any, n: number, by: number): any { let k = 5, s = 0; if (by > 2) k = by; for (let i = 0; i < n; i++) { const t = i * k + 1; if (t >= 0 && t < a.length) s = s * 3 % 1009 + a[t]; s += i + k; } return s; }
function index(a: any, from: number, to: number): any { let s = 0, i = from; for (; i < to; i++) s += a[i] === undefined ? 1 : a[i]; return [s, i]; }
function back(a: any, from: number): any { let s = 0, i = from; for (; i >= 0; i--) s = s * 2 % 1009 + a[i]; return [s, i]; }
function meet(a: any): any { let i = 0, j = a.length - 1, s = 0; while (i < j) { s = (s * 3 + a[i] - a[j]) % 1009; i++; j--; } return [i, j, s]; }
function halves(a: any, v: number): any { let low = 0, high = a.length - 1, n = 0; while (low <= high) { const mid = (low + high) >> 1; n++; if (a[mid] < v) low = mid + 1; else high = mid - 1; } return [low, high, n]; }
function after(a: any, n: number): any { let s = 0, i = 0; while (i < n) { i++; s += a[i] === undefined ? 100 : a[i]; } return [s, i]; }
function twice(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { if (a[i] % 2) i += 2; i++; s = s * 2 % 1009 + i; } return s; }
function moved(n: number): any { let s = 0; for (let i = 2147483600; i < 2147483647; i++) { i = i + n; s++; if (s > 40) return [i, s]; } return s; }
function grid(a: any, w: number, h: number, x0: number): any { let s = 0; for (let y = 0; y < h; y++) for (let x = x0; x < w; x++) { const v = a[y * w + x]; s = s * 2 % 1009 + (v === undefined ? 1 : v); } return s; }
function cube(a: any, n: number, m: number): any { let s = 0; for (let i = 0; i < n; i++) for (let j = 0; j < m; j++) for (let k = 0; k < 3; k++) { const v = a[(i * m + j) * 3 + k]; s = s * 2 % 1009 + (v === undefined ? 1 : v); } return s; }
function pixels(a: any, w: number, h: number): any { let s = 0; for (let y = h - 1; y >= 0; y--) for (let x = w; x-- > 0;) s = s * 2 % 1009 + (a[(y * w + x) * 4 + 3] || 9); return s; }
function table(a: any, n: number): any { for (let i = 0; i < n; i++) for (let j = 0; j <= i; j++) a[i * (i + 1) / 2 + j] = i * 10 + j; let s = 0; for (let i = 0; i < n; i++) for (let j = 0; j <= i; j++) s = s * 2 % 1009 + a[i * (i + 1) / 2 + j]; return s; }
function planes(a: any, frames: number, count: number, from: number): any { let s = 0; for (let c = 0; c < count; c++) for (let i = from; i < from + 4; i++) { const v = a[c * frames + i]; s = s * 3 % 1009 + (v === undefined ? 7 : v); } return s; }
function writes(a: any, w: number, h: number): any { for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) a[y * w + x] = (a[y * w + x] || 0) + y - x; return a; }
function around(a: any, w: number, h: number): any { const out = new Float64Array(w * h); for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) { let s = a[y * w + x]; if (x > 0) s += a[y * w + x - 1]; if (x + 1 < w) s += a[y * w + x + 1]; if (y > 0) s += a[(y - 1) * w + x]; if (y + 1 < h) s += a[(y + 1) * w + x]; out[y * w + x] = s; } return out; }
function given(a: any, by: any, w: number): any { let s = 0; for (let i = 0; i < by.length; i++) { const v = a[by[i] * w + 1]; s = s * 3 % 1009 + (v === undefined ? 5 : v); } return s; }
function signs(n: number, k: number): any { const out: any = []; for (let i = -2; i < n; i++) { const v = i * k; out.push(v, reals[v]); } return out; }
function counts(n: number): any { let c = 0; for (let i = 0; i < n; i++) { if (i % 3 === 0) c++; if (i % 5 === 0) c--; } return c; }
function powers(n: number): any { let p = 1, q = 1; for (let i = 0; i < n; i++) { p = p * 3; q = q * 2 % 1000003; } return [p, q, bytes[p % 64]]; }
function wide(n: number): any { let s = 0; for (let i = 0; i < n; i++) s += i * 100003; return [s, bytes[s % 64]]; }
function steps(a: any, n: number, k: number): any { let s = 0; for (let i = 0, j = 0; i < n; i++, j += k) { const v = a[j]; s = s * 3 % 1009 + (v === undefined ? 2 : v); } return s; }
function shrinks(n: any): any { let s = 0; for (let i = 0; i < n; i++) { s += i; if (i === 4) n = 9; if (i === 6) n = "8"; } return s; }
function fromMemory(a: any): any { let s = 0; for (let i = 0; i < 8; i++) { const v = a[i]; if (v < 2147483647) s += v + 1; if (v > -2147483648) s += v - 1; s = s % 100003; } return s; }
function leaves(n: number): any { let i = 0, s = 0; while (true) { if (i >= n) break; i += 5; s += bytes[i]; if (s > 700) { i -= 3; s = 0; } } return [i, s]; }

const edge = 2147483647;
const cases: any[] = [
  () => [up(list, 0, 20, 1), up(list, edge - 5, edge, 1), up(list, edge - 5, edge + 9, 1), up(list, edge - 5, edge, 7), up(list, edge - 5, 1e12, 1e9), up(list, -edge - 9, -edge + 9, 1), up(list, 0, 10.5, 1), up(list, 0.5, 9, 1), up(list, 0, NaN, 1), up(list, 0, Infinity, 1), up(list, 0, 9, 0), up(list, 0, 9, -1), up(list, 5, 1e10, 1e9), up(list, 0, Infinity, 2147483647), up(list, 1, 9e15, 2147483000)],
  () => [upto(list, 0, 9), upto(list, edge - 4, edge), upto(list, edge - 4, edge - 1), upto(list, edge - 4, edge + 4), upto(list, 0, 3.7), upto(list, -edge - 3, -edge), upto(list, 4, -Infinity), over(list, 0, 9), over(list, edge - 9, edge), over(list, edge - 9, edge - 1), over(list, edge - 9, edge + 1), over(list, edge - 9, edge + 20), over(list, 3, 8.5)],
  () => [down(list, 9, 0), down(list, -edge + 4, -edge - 1), down(list, -edge + 4, -edge - 6), down(list, -edge, -Infinity), down(list, 3, 0.5), down(list, edge + 5, edge - 5), down(list, 1, NaN)],
  () => [downto(list, 9, 0), downto(list, -edge + 4, -edge - 1), downto(list, -edge + 4, -edge), downto(list, -edge, -1e10), downto(list, 3, 0.5)],
  () => [mirrored(list, 0, 9), mirrored(list, edge - 9, edge), mirrored(list, edge - 9, edge + 7), mirrored(list, 2, 7.5), mirrored(list, 5, 1), mirrored(list, -5, 5)],
  () => [passed(list, 0, 1), passed(list, 9, 1), passed(list, -40, 3), passed(list, 6, 2147483640), reset(list, 9, 2147483647), reset(list, 9, 4), reset(list, 9, 2147483646), reset(list, 2147483647, 2147483647), reset(list, 9, -9)],
  () => [negative(list, 40), negative([1, 2.5, -1.5, 3, 0, 1, 2], 7), negative([0, 0, -3.5, 1, 2, 1, 1], 5), negative([0.5, 0.5, 1.5, -2, 1, 1], 6)],
  () => [strides(list, 9, 4, 0), strides(list, 9, 2147483647, 5), strides(list, 9, -2147483648, 5), strides(list, 60, 2147483647, 2147483647), strides(list, 5, 0.5, 1), strides(list, 5, 1e15, 3), squares(list, 5, 2, 3), squares(list, 40, 2147483647, 3), squares(list, 9, 2147483647, 2), squares(list, 5, -3, 3), squares(list, 4, 30000000, 9)],
  () => [again(list, 0, 30), again(list, edge - 9, edge), again(list, edge - 8, edge), again(list, edge - 7, edge), again(list, edge - 9, edge + 1), under(list, 9, 90), under(list, -edge + 9, 90), under(list, -edge, -edge + 2), under(list, 4, 4), below(list, 9, 20), below(list, -edge, 7), below(list, -edge + 1, -edge + 1), below(list, -edge, -edge + 2), lengths([[1], [2, 3], [], [4]], 4), lengths([[1], { length: -9 }, [4], [1, 2]], 4), lengths([[1], [4], { length: -99 }], 3), lengths([[1], { length: 0.5 }, [1, 2]], 3), lengths(['abc', [1], { length: -2147483648 }, []], 4)],
  () => [jumps(list, 0), jumps(list, 30), jumps(list, edge), jumps(list, -3), earlier(list, 300, 60), earlier(list, 100, 100), earlier(list, 104, 100), earlier(list, 0, 104)],
  () => [runaway(list, 9, 3), runaway(list, 9, 1073741827), [3, 100000007, 400000001, 1073741827].map((w: any): any => [masked(list, 9, w), rounded(9, w)]), runaway(list, 2147483646, 2147483645), runaway(list, 9, -1999999973), chosen(list, 9, 1), chosen(list, 9, 3), chosen(list, 9, 0.5), chosen(list, 9, 7.5), chosen(list, 9, 2147483647)],
  () => [index(list, 0, 40), index(list, 0, 45), index(list, -3, 4), index(bytes, 0, 64), index(bytes, 60, 70), index(reals, 0, 63.5), index(reals, 0.5, 3), index(words, 0, 8), index("abc", 0, 5)],
  () => [back(list, 39), back(list, 41), back(bytes, 63), back(reals, 2.5), back(words, 7), back(list, -1)],
  () => [meet(list), meet(bytes), meet(reals), meet([]), meet([1]), meet([1, 2]), halves([1, 3, 5, 7, 9, 11], 6), halves(reals, 7), halves(reals, -1), halves(reals, 99)],
  () => [after(list, 40), after(bytes, 64), after(bytes, 10), twice(list, 38), twice(bytes, 64), moved(0), moved(1), moved(30), moved(-1)],
  () => [grid(list, 5, 8, 0), grid(bytes, 8, 8, 0), grid(bytes, 8, 9, 0), grid(bytes, 8, 8, -2), grid(reals, 65536, 2, 65530), grid(reals, 2147483647, 1, 2147483640), grid(reals, 2147483647, 3, 2147483640), grid(reals, 1e10, 2, 1e10 - 3), grid(reals, 4.5, 4, 0), grid(reals, -4, 3, -9), grid(reals, 8, -1, 0)],
  () => [cube(bytes, 4, 5), cube(list, 3, 4), cube(reals, 6, 5), cube(reals, 2, 0), pixels(bytes, 4, 4), pixels(list, 3, 3), pixels(reals, 5, 4)],
  () => [table([], 8), table(new Float64Array(36), 8), table(new Float64Array(30), 8), table(new Int32Array(10), 4)],
  () => [planes(reals, 16, 4, 0), planes(reals, 16, 4, 14), planes(bytes, 40000000, 3, 0), planes(bytes, 1125899906842624, 2, 0), planes(bytes, 900719925474099, 11, 0), planes(bytes, 9007199254740991, 3, 1), planes(bytes, -16, 3, 40)],
  () => [writes(new Float64Array(12), 3, 4), writes(new Uint8Array(12), 4, 3), writes([], 2, 2), writes([1, 2, 3, 4], 2, 2), writes(new Int32Array(5), 3, 2)],
  () => [around(reals, 8, 8), around(bytes, 4, 16), around(list, 10, 4), around(list, 11, 4)],
  () => [given(bytes, [1, 2, 3], 5), given(bytes, words, 3), given(reals, words, 65536), given(list, [0, 1, 40], 20), given(list, [0.5, 1], 2), given(bytes, words, 2147483647)],
  () => [signs(3, 3), signs(3, -3), signs(3, 0), signs(2, 0.5), signs(1, 2147483647), signs(1, 9007199254740991)],
  () => [counts(100), counts(0), powers(10), powers(25), powers(45), wide(10), wide(400), wide(500000), steps(reals, 10, 6), steps(reals, 12, 6), steps(reals, 5, -1), steps(bytes, 9, 1073741824), steps(bytes, 5, 0.5)],
  () => [shrinks(20), shrinks(3), shrinks("7"), fromMemory(words), fromMemory(list), leaves(60), leaves(58), at(bytes, 3)],
];
for (let i = 0; i < cases.length; i++) { console.log(i, attempt(cases[i])); console.log(i, attempt(cases[i])); }
'''


class Ranges:
    """Random loops whose counters steer indexes, between small and extreme numbers."""

    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.made = 0

    def pick(self, *choices):
        return self.rng.choice(choices)

    def bound(self):
        return self.pick('n', 'n', 'm', 'a.length', 'b.length', '9', '20', '7.5', 'n - 1', 'm + 2', 'k')

    def index(self, names):
        i, j = self.rng.choice(names), self.rng.choice(names)
        return self.pick(i, i, f'{i} * n + {j}', f'{i} * n + {j}', f'{i} * m + {j}', f'({i} * m + {j}) * 2 + 1', f'{i} + {j}', f'{i} - {j}', f'{i} + 1', f'{i} - 1', f'{i} * k', f'({i} * n + {j}) * m + {i}',
                         f'{i} * {self.pick(2, 3, 4, 65536)} + {j}', f'({i} + {j}) >> 1', f'n - {i}', f'{i} * n - {j}')

    def step(self, name):
        return self.pick(f'{name}++', f'{name}++', f'{name}++', f'{name} += {self.pick(2, 3, 5)}', f'{name} += k', f'{name} = {name} + 1')

    def loop(self, names, depth):
        name, self.made = f'i{self.made}', self.made + 1
        start = self.pick('0', '0', '0', '1', '-2', 'k', self.rng.choice(names) if names else '0', 'n - 3')
        if self.rng.random() < .2:
            end = self.pick('n', 'm', 'k', 'n + 1', '2147483646', '2147483647')
            head = f'let {name} = {end} - {self.pick(3, 5, 8)}; {name} {self.pick("<", "<=")} {end}; {self.step(name)}'
        elif self.rng.random() < .75:
            head = f'let {name} = {start}; {name} {self.pick("<", "<", "<", "<=", "!==")} {self.bound()}; {self.step(name)}'
        else:
            head = f'let {name} = {self.bound()}; {name} {self.pick(">", ">=")} {self.pick("0", "0", "1", "-3")}; {self.pick(f"{name}--", f"{name} -= 2", f"{name}--")}'
        inner = names + [name]
        body = []
        for _ in range(self.pick(1, 2, 3)):
            body.append(self.line(inner, depth))
        if depth < 2 and self.rng.random() < (.75 if depth == 0 else .35):
            body.append(self.loop(inner, depth + 1))
        self.rng.shuffle(body)
        return f'for ({head}) {{ if (++turns > 400) return [s, c, turns]; {" ".join(body)} }}'

    def line(self, names, depth):
        roll, a = self.rng.random(), self.pick('a', 'b')
        if roll < .4:
            if self.rng.random() < .7:
                t, self.made = f't{self.made}', self.made + 1
                test = self.pick(f'{t} >= 0 && {t} < {a}.length', f'{t} < {a}.length && {t} >= 0', f'0 <= {t} && {a}.length > {t}')
                return f'const {t} = {self.index(names)}; if ({test}) s = (s * 3 + ({a}[{t}] || {self.pick(1, 5)})) % 1009; {self.pick("", f"s = (s + {t}) % 1009;", f"c = {t};")}'
            return f's = (s * 3 + (({a}[{self.index(names)}] as any) || {self.pick(1, 5)})) % 1009;'
        if roll < .52:
            return f'if ({self.rng.choice(names)} {self.pick("<", ">", ">=", "===")} {self.pick("n", "m", "3", "0", self.rng.choice(names))}) s = (s + {a}[{self.index(names)}]) % 1009;'
        if roll < .64:
            return f'{{ const t = {self.index(names)}; if (t >= 0 && t < {a}.length) {a}[t] = (t + s) % 50; }}'
        if roll < .72:
            return f'c {self.pick("+=", "-=", "=")} {self.index(names)};'
        if roll < .78:
            return f'if (s % 7 === {self.pick(0, 1, 2)}) {self.pick("continue", "break")};'
        if roll < .86:
            return f'{self.rng.choice(names)} += {self.pick("1", "2", "0", "k")};'
        if roll < .92:
            return f'{self.pick("n", "m", "k")} {self.pick("+=", "-=")} {self.pick(1, 2)};'
        return f's = (s + {self.index(names)}) % 1009;'

    def program(self, functions=12):
        lines = [SHOW]
        for f in range(functions):
            lines.append(f'function l{f}(a: any, b: any, n: number, m: number, k: number): any {{ let s = 0, c = 0, turns = 0; {self.loop([], 0)} return [s, c, turns, n, m, k]; }}')
        lines.append('const arrays = (): any => { const a: any = [], b = new Float64Array(30), d = new Uint8Array(48); for (let i = 0; i < 24; i++) { a.push(i * 5 % 13); b[i] = i / 2; d[i] = i * 9; } return [a, b, d]; };')
        for f in range(functions):
            for given in ('5, 6, 1', '4, 5, 2', '0, 3, -1', '8, 3, 0.5', '2147483647, 2, 3', '2147483650, 2147483647, 1', '9, 2147483647, 2147483647', '-2147483640, -2147483648, -1', '3, 2147483646, 1', '-2147483648, 4, 2', '6.5, 4, 1', '1e10, 3, 1073741824', 'NaN, 5, 1', '5, Infinity, 2'):
                if self.rng.random() < .5:
                    lines.append(f'{{ const v = arrays(); console.log({f}, attempt((): any => l{f}(v[{self.pick(0, 1, 2)}], v[{self.pick(0, 1, 2)}], {given})), show(v)); }}')
        return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=3)
    parser.add_argument('--seed', type=int, help='run only this seed')
    args = parser.parse_args()
    if args.seed is None:
        check('range-cases', SHOW + CASES)
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'ranges-{seed}', Ranges(seed).program())


if __name__ == '__main__':
    sys.exit(main())
