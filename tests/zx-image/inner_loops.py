#!/usr/bin/env python3
"""Inner loops that go past the ends of their arrays against Node, as TypeScript and as
JavaScript, interpreted and as native binaries.

A native inner loop checks the first and the last index when it starts, and no others if
both lie inside the array. The programs here have arrays that are one too short, start
before the first element, count down and in larger steps, change their counter, their end
or the array on the way, and leave early.

    python3 tests/zx-image/inner_loops.py [--seeds 3] [--seed N]
"""
import argparse
import random
import re
import sys

from loop_shapes import SHOW, check

CASES = '''const list = (n: number, k = 3): any => { const a: any = []; for (let i = 0; i < n; i++) a.push(i * k % 17); return a; };
const reals = (n: number): any => { const a = new Float64Array(n); for (let i = 0; i < n; i++) a[i] = i / 4; return a; };
const bytes = (n: number): any => { const a = new Uint8Array(n); for (let i = 0; i < n; i++) a[i] = i * 7; return a; };
const or = (v: any): any => v === undefined ? 1000 : v;

function product(a: any, b: any, c: any, n: number): any { for (let i = 0; i < n; i++) for (let j = 0; j < n; j++) { let s = 0; for (let k = 0; k < n; k++) s += a[i * n + k] * b[k * n + j]; c[i * n + j] = s; } return c; }
function row(a: any, n: number, w: number, r: number): any { let s = 0; for (let i = 0; i < n; i++) s = (s * 3 + or(a[r * w + i])) % 10007; return s; }
function beside(a: any, n: number, d: number): any { let s = 0; for (let i = 0; i < n; i++) s = (s * 3 + or(a[i + d])) % 10007; return s; }
function next(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) if (a[i] > a[i + 1]) s++; return s; }
function last(a: any, n: number): any { let s = 0; for (let i = 0; i <= n; i++) s = (s * 3 + or(a[i])) % 10007; return s; }
function mirror(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) s = (s * 3 + or(a[n - 1 - i])) % 10007; return s; }
function strides(a: any, from: number, to: number): any { let s = 0; for (let i = from; i < to; i += 3) s = (s * 3 + or(a[i]) + or(a[i + 2])) % 10007; return s; }
function backwards(a: any, from: number, to: number): any { let s = 0; for (let i = from; i >= to; i -= 2) s = (s * 3 + or(a[i]) + or(a[i - 1])) % 10007; return s; }
function above(a: any, from: number, to: number): any { let s = 0; for (let i = from; i > to; i--) s = (s * 3 + or(a[i])) % 10007; return s; }
function turned(a: any, n: number): any { let s = 0; for (let i = 0; n > i; i++) s = (s * 3 + or(a[i])) % 10007; return s; }
function until(a: any, n: number): any { let s = 0, i = 0; while (true) { if (i >= n || i > 40) break; s = (s * 3 + or(a[i])) % 10007; i++; } return [s, i]; }
function unless(a: any, n: number): any { let s = 0, i = 0; for (; !(i > n); i++) { if (i > 40) break; s = (s * 3 + or(a[i])) % 10007; } return [s, i]; }
function scaled(a: any, n: number, k: number): any { let s = 0; for (let i = 0; i < n; i++) s = (s * 3 + or(a[i * k + 1])) % 10007; return s; }
function squared(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) s = (s * 3 + or(a[i * i])) % 10007; return s; }
function shrinks(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { s = (s * 3 + or(a[i])) % 10007; n--; } return [s, n]; }
function grows(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { s = (s * 3 + or(a[i])) % 10007; if (n < 30) n++; } return [s, n]; }
function skips(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { if (a[i] % 3 === 0) i++; s = (s * 3 + or(a[i])) % 10007; } return s; }
function waits(a: any, n: number): any { let s = 0, i = 0, t = 0; while (i < n) { s = (s * 3 + or(a[i])) % 10007; if (++t % 3 === 0) i++; } return [s, i, t]; }
function behind(a: any, n: number): any { let s = 0, i = 0; while (i < n) { i++; s = (s * 3 + or(a[i])) % 10007; } return [s, i]; }
function both(a: any, n: number): any { let s = 0, i = 0; while (i < n) { const x = or(a[i]); i++; s = (s * 3 + x - or(a[i])) % 10007; } return s; }
function swaps(a: any, b: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { s = (s * 3 + or(a[i])) % 10007; if (i === 4) { const t = a; a = b; b = t; } } return s; }
function moved(a: any, n: number): any { let s = 0, d = 0; for (let i = 0; i < n; i++) { s = (s * 3 + or(a[i + d])) % 10007; if (i === 5) d = 9; } return s; }
function pushes(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { if (i % 2) a.push(i); s = (s * 3 + or(a[i])) % 10007; } return [s, a.length]; }
function pops(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { if (i % 2) a.pop(); s = (s * 3 + or(a[i])) % 10007; } return [s, a.length]; }
function cuts(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { if (i === 6) a.length = 8; s = (s * 3 + or(a[i])) % 10007; } return [s, a.length]; }
function writes(a: any, n: number, d: number): any { for (let i = 0; i < n; i++) a[i + d] = i * 2; return a; }
function shifts(a: any, n: number): any { for (let i = n; i > 0; i--) a[i] = a[i - 1]; return a; }
function sorts(a: any): any { for (let i = 1; i < a.length; i++) { const v = a[i]; let j = i - 1; while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; } a[j + 1] = v; } return a; }
function own(a: any): any { let s = 0; for (let i = 0; i < a.length; i++) s = (s * 3 + or(a[a.length - i]) + a[i]) % 10007; return s; }
function lines(a: any, w: number): any { let s = 0; for (let i = 0; i < a.length; i++) { const r = a[i]; for (let j = 0; j < w; j++) s = (s * 3 + or(r[j])) % 10007; } return s; }
function around(a: any, w: number, h: number): any { let s = 0; for (let y = 1; y < h - 1; y++) for (let x = 1; x < w - 1; x++) { const p = y * w + x; s = (s * 3 + or(a[p - w]) + or(a[p + w]) + or(a[p - 1]) + or(a[p + 1]) - 4 * or(a[p])) % 10007; } return s; }
function found(a: any, n: number, v: number): any { let i = 0; while (i < n && a[i] !== v) i++; return i; }
function sized(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { if (i >= a.length) continue; s = (s * 3 + a[i]) % 10007; } return s; }
function once(a: any, n: number, k: number): any { let s = 0; for (let i = 0; i < n; i++) s = (s * 3 + or(a[k])) % 10007; return s; }
function fixed(a: any): any { let s = 0; for (let i = 0; i < 24; i++) s = (s * 3 + or(a[i])) % 10007; for (let i = 0; i < 4; i++) s = (s * 3 + or(a[i])) % 10007; return s; }
function nested(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { for (let j = i; j < n; j++) s = (s * 3 + or(a[j])) % 10007; for (let j = i; j >= 0; j--) s = (s * 5 + or(a[j + i])) % 10007; } return s; }
function leaps(a: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { s = (s * 3 + or(a[i])) % 10007; if (s % 3 === 0) i += 3; } return s; }
function hops(a: any, n: number): any { let s = 0, i = 0; while (i < n) { s = (s * 3 + or(a[i])) % 10007; if (s % 3 === 0) { i = i + 3; continue; } i = i + 1; } return [s, i]; }
function trades(a: any, b: any, n: number): any { let s = 0; for (let i = 0; i < n; i++) { s = (s * 3 + or(a[i])) % 10007; a = b; } return s; }
function carried(a: any, n: number, p: number): any { let s = 0; for (let i = 0; i < n; i++) { s = (s * 3 + or(a[p])) % 10007; p = i + 1; } return [s, p]; }
function endless(a: any, n: number, d: number): any { let s = 0; for (let i = 0; i < n; i++) { const v = a[i * 2 + 3]; if (v === undefined) break; s = (s * 3 + v + or(a[i * 4 + 5])) % 10007; } return s + d; }
function headed(a: any, n: number): any { let s = 0, i = 0; for (; s = (s * 3 + or(a[i])) % 10007, i < n; i++) s++; return [s, i]; }
function letters(t: string, n: number): any { let s = ""; for (let i = 0; i < n; i++) s = t[i] + s; return s; }

const holes: any = [1, 2, , 4, 5, 6, , 8, 9, 10], mixed: any = [1, "2", null, 4, undefined, 6, true, 8, 9, 10];
for (const make of [list, reals, bytes]) {
  for (const n of [0, 1, 2, 3, 5, 8]) for (const less of [0, 1, 2]) {
    const size = Math.max(0, n * n - less);
    console.log(n, less, attempt(() => show(product(make(size), make(n * n), new Float64Array(n * n), n))), attempt(() => show(product(make(n * n), make(size), make(n * n), n))), attempt(() => show(product(make(n * n), make(n * n), make(size), n))));
  }
  const some: any = [["next", next], ["last", last], ["mirror", mirror], ["turned", turned], ["until", until], ["unless", unless], ["squared", squared], ["shrinks", shrinks], ["grows", grows], ["skips", skips], ["behind", behind], ["both", both], ["moved", moved], ["shifts", shifts], ["sized", sized], ["nested", nested], ["waits", waits], ["headed", headed], ["leaps", leaps], ["hops", hops]];
  for (const [name, f] of some) console.log(name, ...[0, 1, 9, 10, 11, 12, 10.5, -1, NaN].map((n) => { const a = make(10); return attempt(() => show(f(a, n))); }));
  for (const [r, w] of [[0, 5], [1, 5], [2, 5], [-1, 5], [1, 4.5], [3, 2147483647], [-3, 2147483647], [1, 4294967296], [2, 1125899906842624], [0, NaN]]) console.log("row", r, w, attempt(() => row(make(10), 5, w, r)), attempt(() => scaled(make(10), 5, w)), attempt(() => scaled(make(12), 3, r)));
  for (const d of [-11, -10, -5, -1, 0, 1, 2, 5, 9, 10, 0.5, 2147483640, -2147483648, 9007199254740991]) console.log("beside", d, attempt(() => beside(make(10), 10, d)), attempt(() => beside(make(10), 5, d)), attempt(() => once(make(10), 3, d)));
  for (const [from, to] of [[0, 9], [0, 10], [0, 7], [1, 10], [-1, 5], [-3, 3], [0, 8.5], [0.5, 6], [9, 0], [9, 1], [9, -1], [8, 0], [8, -1], [10, 0], [7, 2.5], [7, NaN], [2147483640, 2147483650], [-2147483640, -2147483650]]) console.log("strides", from, to, attempt(() => strides(make(10), from, to)), attempt(() => backwards(make(10), from, to)), attempt(() => above(make(10), from, to)));
  console.log("ends", attempt(() => show(pushes(make(10), 14))), attempt(() => show(pops(make(10), 10))), attempt(() => show(cuts(make(10), 10))), attempt(() => show(own(make(10)))), fixed(make(24)), fixed(make(23)), fixed(make(30)));
  for (const d of [0, 1, -1, -3, 5]) console.log("writes", d, show(writes(make(10), 9, d)), show(writes(make(10), 10, d)), show(writes(make(10), 6, d)));
  console.log("swaps", swaps(make(10), make(10), 10), swaps(make(10), list(7), 10), swaps(make(5), reals(10), 10), swaps(make(6), bytes(3), 9), show(sorts(make(30))), found(make(10), 10, 9), found(make(10), 12, -5));
  console.log("swapped", swaps(make(10), reals(5), 10), swaps(make(10), bytes(4), 10), swaps(reals(10), make(6), 10), trades(make(10), reals(5), 10), trades(reals(10), make(4), 10), trades(make(10), bytes(3), 10), leaps(make(10), 11), leaps(make(12), 12), leaps(make(12), 14));
  for (const p of [0, 5, 10, 50, -1, -3, 2147483647, 1.5]) console.log("carried", p, attempt(() => show(carried(make(12), 11, p))), attempt(() => show(carried(make(11), 11, p))), attempt(() => show(carried(make(3), 1, p))));
  for (const n of [Infinity, 1e300, -Infinity, 4503599627370496, 9007199254740991, 9223372036854775807, 2147483648, 4294967297]) console.log("endless", n, ...[0, 1, 2, 3, -1].map((d) => attempt(() => endless(make(12), n, d))));
  console.log("around", around(make(30), 6, 5), around(make(29), 6, 5), around(make(24), 6, 5), around(make(30), 5, 6), around(make(20), 6, 5));
  console.log("rows", lines([make(5), make(5), make(5)], 5), lines([make(5), make(4), make(6)], 5), attempt(() => lines([make(5), null, make(6)], 5)), lines([make(5), bytes(5), list(9)], 6));
}
for (const a of [holes, mixed]) console.log(attempt(() => last(a.slice(), 8)), attempt(() => beside(a.slice(), 8, 1)), attempt(() => mirror(a.slice(), 10)), show(shifts(a.slice(), 8)), show(writes(a.slice(), 5, 3)));
console.log(letters("ab\\u00e9d", 4), letters("abcd", 5), letters("", 2), letters("a\\ud83d\\ude00b", 4));
'''


class Inner:
    """Random inner loops over arrays that are about as long as what they count to."""

    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.made = 0

    def pick(self, *choices):
        return self.rng.choice(choices)

    def index(self, name, outer):
        rows = [f'{o} * {self.pick("w", "w", "n", 3)} + {name}' for o in outer] or [name]
        return self.pick(name, name, name, f'{name} + {self.pick(1, 1, 2, "d", "n")}', f'{name} - {self.pick(1, 1, 2, "d")}', f'n - 1 - {name}', f'n - {name}',
                         f'{name} * {self.pick(2, 3, "w", "d")}', f'{name} * w + {self.pick("d", 1, *(outer or [0]))}', *rows, *rows, *rows, 'd', 'n - 1')

    def head(self, name):
        by = self.pick(1, 1, 1, 1, 2, 3)
        step = f'{name}++' if by == 1 else f'{name} += {by}'
        roll = self.rng.random()
        if roll < .7:
            end = self.pick('n', 'n', 'w', 'a.length', 'n - 1', 'n + 1', 'n * 2', '20')
            test = f'{name} {self.pick("<", "<", "<=")} {end}' if self.rng.random() < .85 else f'{end} {self.pick(">", ">=")} {name}'
            return f'let {name} = {self.pick(0, 0, 0, 1, "d", -1)}; {test}; {step}'
        start = self.pick('n', 'n - 1', 'w', 'a.length - 1')
        return f'let {name} = {start}; {name} {self.pick(">", ">=", ">=")} {self.pick(0, 0, 0, 1, "d", -1)}; {step.replace("+", "-")}'

    def line(self, name, outer):
        roll, a, i = self.rng.random(), self.pick('a', 'a', 'b'), self.index(name, outer)
        if roll < .5:
            read = self.pick(f'or({a}[{i}])', f'({a}[{i}] | 0)', f'({a}[{i}] | 0)', f'({a}[{i}] || 9)')
            return f's = (s * 3 + {read}) % 10007;'
        if roll < .62:
            return self.pick(f's = (s + or({a}[{i}]) * or({self.pick("a", "b")}[{self.index(name, outer)}])) % 10007;',
                             f's = (s + ({a}[{i}] & {self.pick("a", "b")}[{self.index(name, outer)}])) | 0;')
        if roll < .74:
            guard = f'if ({i} < {self.pick(12, 24, 40)}) ' if self.rng.random() < .8 else f'if (s % {self.pick(2, 3)}) '
            return f'{guard}{a}[{i}] = s % 50;'
        if roll < .8:
            return f'if ({a}[{i}] > {self.pick(3, 9)}) {self.pick("continue", "break")};'
        if roll < .86:
            return f'const t{self.made} = {i}; if (t{self.made} >= 0 && t{self.made} < {a}.length) s += or({a}[t{self.made}]);'
        return self.pick(f'if (s % 5 === 0) {name}{self.pick("++", " += 2", "--")};', 'if (s % 11 === 0) n--;', 'if (s % 13 === 0) d++;', 'if (s % 7 === 0) { const t = a; a = b; b = t; }',
                         f'{a}.push(s);' if self.rng.random() < .5 else f'{a}.length > 9 && {a}.pop && {a}.pop();', 's += d;')

    def loop(self, outer):
        name, self.made = f'i{self.made}', self.made + 1
        body = [f'if (++turns > {self.pick(300, 300, 300, 40)}) return [s, turns];']
        for _ in range(self.pick(1, 1, 2, 3)):
            self.made += 1
            body.append(self.line(name, outer))
        if len(outer) < 2 and self.rng.random() < (.8 if not outer else .3):
            body.insert(self.rng.randrange(1, len(body) + 1), self.loop(outer + [name]))
        return f'for ({self.head(name)}) {{ {" ".join(body)} }}'

    def program(self, functions=14):
        lines = [SHOW, 'const or = (v: any): any => typeof v === "number" ? v : v === undefined ? 1000 : 7;',
                 'const arrays = (n: number): any => { const a: any = [], h: any = [], b = new Float64Array(n), c = new Uint8Array(n), d = new Int32Array(n); for (let i = 0; i < n; i++) { a.push(i * 5 % 13); h[i] = i % 7 === 6 ? "x" : i; b[i] = i / 2; c[i] = i * 9; d[i] = -i; } if (n > 5) delete h[3]; return [a, a.slice(), b, c, d, h]; };']
        for f in range(functions):
            lines.append(f'function l{f}(a: any, b: any, n: number, w: number, d: number): any {{ let s = 0, turns = 0; {self.loop([])} return [s, turns, n, d]; }}')
        for f in range(functions):
            for given in ('6, 6, 1', '5, 4, 0', '4, 6, 2', '0, 3, 1', '10, 1, -1', '7.5, 3, 1', '12, 2, 3', '5, 2147483647, 1', '6, -1, 8', 'NaN, 5, 1', '3, 0.5, 2', '9, 4, 1073741824'):
                if self.rng.random() < .6:
                    n = self.pick(*{'6, 6, 1': (36, 36, 35, 37), '5, 4, 0': (20, 24, 25, 19), '4, 6, 2': (24, 23, 16)}.get(given, (10, 12, 24)))
                    lines.append(f'{{ const v = arrays({n}); console.log({f}, attempt((): any => show(l{f}(v[{self.pick(0, 0, 2, 2, 3, 4, 5)}], v[{self.pick(0, 1, 2, 2, 3, 4)}], {given}))), show(v)); }}')
        return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=3)
    parser.add_argument('--seed', type=int, help='run only this seed')
    args = parser.parse_args()
    if args.seed is None:
        check('inner-cases', SHOW + CASES)
        check('inner-plain', SHOW + re.sub(r'\bor\((\w+\[[^\]]*\])\)', r'(\1 | 0)', CASES))
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'inner-{seed}', Inner(seed).program())


if __name__ == '__main__':
    sys.exit(main())
