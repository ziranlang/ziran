#!/usr/bin/env python3
"""Records and arrays that loops make over and over against Node, as TypeScript and as
JavaScript, interpreted and as native binaries.

A native loop gives a record new values when nothing can reach it any more, instead of
making another one. The programs here keep such records in other variables, arrays,
fields and closures, compare them, add fields to them, change the length of arrays, and
leave their loops in the middle of a turn.

    python3 tests/zx-image/record_shapes.py [--seeds 3] [--seed N] [--spoil]
"""
import argparse
import random
import subprocess
import sys
import tempfile
from pathlib import Path

import loop_shapes
from js_json_adapter import ROOT, run
from loop_shapes import SHOW, check

SHARED = '''const waste = (n: any): any => { let k: any = 0; for (let i = 0; i < n; i++) k += [i, { i }].length; return k; };
let held: any = null, stock: any[] = [];
const gaps: any = [1, 2, , 4, 5];
class V {
  x: any; y: any;
  constructor(x: any, y: any) { this.x = x; this.y = y; }
  add(o: any): any { return new V(this.x + o.x, this.y + o.y); }
  twice(): any { return this.add(this); }
  self(): any { return this; }
  move(k: any): any { this.x = this.x + k; return this; }
  sum(): any { return this.x + this.y; }
  turned(): any { const r = new V(this.y, this.x); r.x = r.x - 1; return r; }
  far(o: any): any { const d = new V(this.x - o.x, this.y - o.y); return d.x * d.x + d.y * d.y; }
  some(o: any): any { return this.x % 2 === 0 ? new V(o.x, 1) : new V(2, this.y); }
  either(o: any): any { return this.x % 3 === 0 ? this : o; }
  keep(): any { held = this; return this.x; }
  stored(): any { const r = new V(this.x, 0); held = r; return r; }
  maybe(): any { return this.x % 4 === 0 ? null : new V(this.x, this.y); }
}
class W extends V { z: any; constructor(x: any) { super(x, x + 1); this.z = 3; } sum(): any { return this.x * 2 + this.z; } }
const made = (x: any, y: any): any => ({ x, y });
const pair = (x: any, y: any): any => [x, y];
const wrap = (v: any): any => ({ v });
const first = (a: any, b: any): any => a;
const total = (a: any): any => a.x + a.y;
const link = (a: any, b: any): any => { a.y = b; return 1; };
'''

CASES = '''function steps(n: any): any { let p: any = new V(0, 0); const d: any = new V(1, 2); for (let i = 0; i < n; i++) p = p.add(d); return p; }
function only(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const p: any = new V(i, 1); s += p.x + p.y; } return s; }
function behind(n: any): any { let p: any = new V(0, 0), q: any = p, s: any = 0; for (let i = 0; i < n; i++) { q = p; p = new V(i, q.x); s += q.x * 2 + p.y; } return [p, q, s]; }
function behind2(n: any): any { let p: any = new V(0, 0), q: any = p, r: any = p, s: any = 0; for (let i = 0; i < n; i++) { r = q; q = p; p = new V(i, r.x); s += r.x * 3 + q.x; } return [p, q, r, s]; }
function best(n: any): any { let b: any = new V(-1, 0); for (let i = 0; i < n; i++) { const p: any = new V((i * 7) % 11, i); if (p.x > b.x) b = p; } return b; }
function every(n: any): any { const all: any = []; for (let i = 0; i < n; i++) { const p: any = new V(i, i); if (i % 3 === 0) all.push(p); } return all; }
function same(n: any): any { let p: any = null, s: any = 0; for (let i = 0; i < n; i++) { const q: any = new V(i, 0); if (p === q) s += 100; if (q === q) s++; p = q; } return s; }
function turns(n: any): any { let a: any = new V(1, 0), b: any = new V(0, 1); for (let i = 0; i < n; i++) { const t: any = a; a = b.add(t); b = t; if (a.x > 1000) a = new V(1, 1); } return [a, b, a === b]; }
function inner(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { let p: any = new V(i, 0); for (let j = 0; j < 5; j++) p = p.add(new V(j, 1)); s += p.sum(); } return s; }
function crossed(n: any): any { const out: any = []; for (let i = 0; i < n; i++) { let p: any = made(i, 0); let q: any = p; for (let j = 0; j < 3; j++) { q = p; p = made(p.y, j); } out.push(p.x + ":" + p.y + ":" + q.x + ":" + q.y); } return out; }
function chain(n: any): any { let p: any = new V(1, 1); for (let i = 0; i < n; i++) { p = p.twice().turned().add(p); if (p.x > 500) p = p.turned().move(-p.x); } return p; }
function passes(n: any): any { let p: any = new V(0, 0), s: any = 0; for (let i = 0; i < n; i++) { const q: any = new V(i, 1); p = p.either(q); s += p.x; } return [p, s]; }
function firsts(n: any): any { let p: any = made(0, 0), s: any = 0; for (let i = 0; i < n; i++) { p = first(made(i, i), p); s += total(p) + total(made(p.x, 1)); } return [p, s]; }
function selves(n: any): any { let p: any = made(0, 0), s: any = 0; for (let i = 0; i < n; i++) { const q: any = new V(i, 2).self(); s += p.x + q.x; p = q; } return [p, s]; }
function moved(n: any): any { let p: any = made(0, 0), s: any = 0; for (let i = 0; i < n; i++) { const q: any = new V(i, 2); s += p.x; p = q.move(1); s += p === q ? 1 : 0; } return [p, s]; }
function kept(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const p: any = new V(i, 5); if (i === n - 3) s += p.keep(); } return [held, s]; }
function stored(n: any): any { const out: any = []; let p: any = new V(0, 0); for (let i = 0; i < n; i++) { const o: any = held; p = new V(i, 1).stored(); out.push(o && o.x, held === p); } return out; }
function nulls(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const p: any = new V(i, 1).maybe(); s += p ? p.x : 100; } return s; }
function kinds(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const p: any = i % 2 ? new V(i, 1) : new W(i); s += p.sum() + p.far(new V(1, 1)); } return s; }
function somes(n: any): any { let p: any = new V(1, 1), q: any = p; for (let i = 0; i < n; i++) { const t: any = p.some(q); q = p; p = t.move(1); } return [p, q]; }
function grows(n: any): any { const out: any = []; for (let i = 0; i < n; i++) { const p: any = made(i, 1); out.push(Object.keys(p).join()); p.z = i; if (i % 2) delete p.x; out.push(Object.keys(p).join()); } return out; }
function frozen(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const p: any = made(i, 1); if (i % 5 === 4) Object.freeze(p); try { p.x = 7; } catch (e) { s += 1000; } s += p.x; } return s; }
function linked(n: any): any { let p: any = null; for (let i = 0; i < n; i++) p = { x: i, y: p }; let s: any = 0; for (let q: any = p; q; q = q.y) s = s * 3 % 1009 + q.x; return s; }
function links(n: any): any { let p: any = made(0, 0); for (let i = 0; i < n; i++) { const q: any = made(i, 0); link(q, p); p = q; } let s: any = 0; for (let q: any = p; q && q.y; q = q.y) s = s * 3 % 1009 + q.x; return s; }
function wraps(n: any): any { let w: any = null; const out: any = []; for (let i = 0; i < n; i++) { const p: any = made(i, 1), old: any = w; w = wrap(p); p.y = i * 2; if (old) out.push(old.v.x + old.v.y); } return out; }
function closures(n: any): any { const all: any = []; for (let i = 0; i < n; i++) { const p: any = made(i, 1); all.push((): any => p.x); p.x = p.x + 1; } return all.map((f: any): any => f()); }
function lists(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const a: any = [i, 1]; a.push(i * 2); if (i % 3 === 0) a.pop(); if (i % 4 === 0) { a.pop(); a.pop(); } s = s * 2 % 1009 + a.length + (a.length ? a[a.length - 1] : 0); } return s; }
function empties(n: any): any { let last: any = null, s: any = 0; for (let i = 0; i < n; i++) { const a: any = []; for (let j = 0; j < i % 7; j++) a.push(j + i); s += a.length + (a[3] === undefined ? 0 : a[3]); last = a; } return [last, s]; }
function tuples(n: any): any { let a: any = 1, b: any = 1; for (let i = 0; i < n; i++) { const t: any = pair(b, (a + b) % 1009); a = t[0]; b = t[1]; } return [a, b]; }
function apart(n: any): any { let a: any = 1, b: any = 2; for (let i = 0; i < n; i++) { [a, b] = [b, a + i]; const o: any = { x: b, y: a }; const { x, y } = o; a = x - y; } return [a, b]; }
function olds(n: any): any { let a: any = [0, 0], b: any = a; const out: any = []; for (let i = 0; i < n; i++) { b = a; a = [i, b[0]]; a.push(b.length); b.push(9); out.push(a.length * 10 + b.length); } return [a, b, out]; }
function leaves(n: any): any { let p: any = made(0, 0), q: any = p, s: any = 0; for (let i = 0; i < n; i++) { q = p; p = made(i === 9 ? "nine" : i, q.x); s = typeof p.x === "string" ? s : s + p.x * 2; if (i === 12) s = s + 0.5; if (i === 15) s = "s" + s; if (i === 16) s = q.x; } return [p, q, s]; }
function between(n: any): any { let q: any = made(5, 6), s: any = 0; const a: any = [1, 2, 3, "four", 5, , 7]; for (let i = 0; i < n; i++) { const t: any = q.x; q = made(i, t); s = s + t + (a[i % 7] === undefined ? 1 : a[i % 7]); if (typeof s === "string") s = s.length + q.y; } return [q, s]; }
function resumes(n: any): any { let q: any = made(5, 6), s: any = 0; for (let i = 0; i < n; i++) { const t: any = q.x, r: any = made(i, t); if (gaps[i % 5] === undefined) s += 100; q = r; s = (s * 3 + t + r.y) % 1009; } return [q, s]; }
function resumes2(n: any): any { let q: any = [5, 6], s: any = 0; for (let i = 0; i < n; i++) { const t: any = q[0], r: any = [i, t, 0]; s = (s * 2 + (gaps[(i * 3) % 5] || 7)) % 1009; r.push(t); q = r; } return [q, s]; }
function holds(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const o: any = held || made(0, 0); const p: any = new V(i, 1).stored(); s = (s * 3 + o.x * 2 + p.x) % 1009; } return [held, s]; }
function breaks(n: any): any { let p: any = null; for (let i = 0; i < n; i++) { p = made(i, p ? p.x : 0); if (i % 2) continue; if (p.x > 13) break; } return p; }
function throws(n: any): any { let p: any = made(0, 0); try { for (let i = 0; i < n; i++) { p = made(i, p.x); if (i === 14) p.no.where = 1; } } catch (e: any) { return [p, e instanceof TypeError]; } return p; }
function large(n: any): any { let p: any = made(2147483640, 0), q: any = p; for (let i = 0; i < n; i++) { const t: any = made(p.x + 1, q.x); q = p; p = t; } return [p, q]; }
function collects(n: any): any { let p: any = new V(0, 0), q: any = p; const all: any = []; for (let i = 0; i < n; i++) { q = p; p = p.add(new V(1, i % 3)); if (i % 40 === 7) { waste(4000); all.push(q); } } return [p, q, all]; }
function globals(n: any): any { const out: any = []; for (let i = 0; i < n; i++) { const p: any = made(i, 0); if (i % 4 === 0) held = p; out.push(held.x); } return out; }
function stocks(n: any): any { stock = []; for (let i = 0; i < n; i++) { const p: any = made(i, 0); stock[i % 3] = p; p.y = stock[0].x; } return stock; }
function texts(n: any): any { let s: any = ""; for (let i = 0; i < n; i++) { const p: any = made("a" + i, i); s = p.x + p.y; } return s; }
function spread(n: any): any { let p: any = { x: 1, y: 2 }; for (let i = 0; i < n; i++) { const q: any = { ...p, x: i }; p = q; } return p; }

for (const [name, run] of Object.entries({ steps, only, behind, behind2, best, every, same, turns, inner, crossed, chain, passes, firsts, selves, moved, kept, stored, nulls, kinds, somes, grows, frozen, linked, links, wraps, closures, lists, empties, tuples, apart, olds, leaves, between, resumes, resumes2, holds, breaks, throws, large, collects, globals, stocks, texts, spread } as any)) {
  const f: any = run;
  for (const n of [0, 1, 2, 3, 5, 10, 17, 40, 300]) console.log(name, n, attempt((): any => f(n)));
}
let p: any = new V(0, 1), q: any = p, sum: any = 0;
for (let i = 0; i < 2000; i++) { q = p; p = p.add(new V(1, 1)); sum += q.x; }
console.log(show(p), show(q), sum);
for (let i = 0; i < 60; i++) { const t: any = [i, sum]; sum = i === 30 ? "s" : typeof sum === "string" ? t.length : t[1] + t[0]; }
console.log(sum);
'''


class Records:
    """Random loops that make, hand on, keep and compare records and arrays."""

    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.inner = 0

    def pick(self, *choices):
        return self.rng.choice(choices)

    def record(self):
        return self.pick('p', 'q', 'r')

    def number(self, depth=0):
        roll = self.rng.random()
        if depth > 1 or roll < .3:
            return self.pick('i', 'i', 's', '1', '2', '3', '0.5', '7')
        if roll < .6:
            return f'{self.record()}.{self.pick("x", "y")}'
        if roll < .66:
            return f'{self.pick("a", "b")}[{self.pick("0", "1", "0", "i % 3")}]'
        if roll < .7:
            return f'{self.pick("a", "b")}.length'
        if roll < .76:
            return self.pick(f'{self.record()}.sum()', f'total({self.record()})', f'{self.record()}.far({self.record()})')
        return f'({self.number(depth + 1)} {self.pick("+", "+", "-", "*")} {self.number(depth + 1)})'

    def small(self):
        return f'tidy({self.number()})' if self.rng.random() < .7 else self.pick('i', '1', 's', 'i % 5')

    def test(self):
        return self.pick(f'i % {self.pick(2, 3, 4, 7)} === {self.pick(0, 1)}', f'{self.record()} === {self.record()}', f'{self.record()}.x > {self.small()}', 's % 2 === 0',
                         f'{self.record()} !== {self.record()}', 'a === b')

    def value(self):
        """A record."""
        one, two = self.record(), self.record()
        return self.pick(f'new V({self.small()}, {self.small()})', f'new V({self.small()}, {self.small()})', f'made({self.small()}, {self.small()})', f'new V({one}.x, i)',
                         f'cut({one}.add({two}))', f'{one}.add({two}).turned()', f'{one}.turned()', f'{one}.self()', f'{one}.move(1)', f'{one}.some({two})', f'{one}.either({two})',
                         f'({self.test()} ? {one} : {two})', f'({self.test()} ? {one} : new V(i, 1))', f'first({one}, {two})', f'({one}.maybe() || {two})', one, one, f'new W({self.small()})',
                         f'{one}.stored()', f'new V({one}.y, {two}.x).self()')

    def line(self, depth):
        roll, one, two = self.rng.random(), self.record(), self.record()
        if roll < .14:
            made = self.pick(f'new V({self.small()}, {two}.x)', f'made({self.small()}, {one}.y)', f'{{ x: {two}.y, y: i }}', f'{two}.turned()')
            return self.pick(f'q = p; p = {made};', f'q = p; p = {made};', f'r = q; q = p; p = {made};', f'b = a; a = [{self.small()}, b[0]];')
        if roll < .34:
            return f'{one} = {self.value()};'
        if roll < .44:
            return f's = {self.small()} + {self.small()}; s = tidy(s);'
        if roll < .5:
            return f'{self.pick("a", "b")} = {self.pick(f"[{self.small()}, {self.small()}]", "a", "b", f"pair({self.small()}, i)", f"[i, 1, {self.small()}]", f"[{self.small()}]")};'
        if roll < .56:
            return self.pick(f'a.push({self.small()});', f'b.push({self.small()});', 'a.pop();', f'b[0] = {self.small()};', f'if (a.length > 1) a[1] = {self.small()};')
        if roll < .62:
            return self.pick(f'{one}.{self.pick("x", "y")} = {self.small()};', 's = tidy(s + (gaps[i % 5] === undefined ? 1 : 2));')
        if roll < .67:
            return f'const t{(n := self.next())}: any = {self.value()}; s = tidy(s + t{n}.x); {self.pick("", f"{one} = t{n};")}'
        if roll < .72:
            return f'if ({self.test()}) all.push({self.pick(one, one, "a", f"[{one}, {two}]", f"wrap({one})", f"(): any => {one}")});'
        if roll < .75:
            return f'if (i === {self.pick(3, 9, 14)}) {self.pick(f"{one}.keep();", f"held = {one};", "waste(3000);", f"{one}.z = i;", f"{one}.x = 0.25;", f"s = {one}.y + 0.5;", f"stock = [{one}, {two}];")}'
        if roll < .79:
            return self.pick(f'if (i % 9 === 8) {self.pick("continue", "break")};', f's = tidy(s + ({one} === held ? 1 : 0));', f'if (held) s = tidy(s + held.x);')
        if roll < .88 and depth < 2:
            return f'if ({self.test()}) {{ {self.block(depth + 1)} }}' + (f' else {{ {self.block(depth + 1)} }}' if self.rng.random() < .5 else '')
        if roll < .94 and depth < 1:
            n = self.next()
            return f'for (let j{n} = 0; j{n} < {self.pick(2, 3, 6)}; j{n}++) {{ {self.block(depth + 1).replace("continue", "s = 1").replace("break", "s = 2")} }}'
        return f's = tidy(s + {self.number()});'

    def next(self):
        self.inner += 1
        return self.inner

    def block(self, depth):
        return ' '.join(self.line(depth) for _ in range(self.pick(1, 2, 3, 4) if depth else self.pick(2, 4, 5, 7)))

    def program(self, functions=10):
        lines = [SHOW, SHARED,
                 # Numbers would only grow from turn to turn.
                 'const tidy = (v: any): any => v < 1e6 && v > -1e6 ? v : 3;',
                 'const cut = (v: any): any => v.x < 1e6 && v.x > -1e6 && v.y < 1e6 && v.y > -1e6 ? v : new V(1, 2);']
        for i in range(functions):
            lines.append(f'function l{i}(n: any): any {{ let p: any = new V(1, 2), q: any = {self.pick("p", "new V(3, 4)")}, r: any = {self.pick("p", "q", "made2(5, 6)")}, a: any = [1, 2], b: any = {self.pick("a", "[3, 4]")}, s: any = 0; '
                         f'const all: any = []; held = null; for (let i = 0; i < n; i++) {{ {self.block(0)} }} '
                         'return [p, q, r, a, b, s, p === q, q === r, held, all.map((v: any): any => typeof v === "function" ? v() : v)]; }')
        lines.insert(3, 'const made2 = (x: any, y: any): any => new V(x, y);')
        for i in range(functions):
            for n in 1, 4, 11, 30:
                lines.append(f'console.log({i}, {n}, attempt((): any => l{i}({n})));')
        return '\n'.join(lines)


# A loop that makes a record it drops, and one that keeps it, so that each is a new one.
REMADE = '''class P { x: number; y: number; constructor(x: number, y: number) { this.x = x; this.y = y; } }
let kept: P | null = null;
const measure = (run: () => number): number => {
  const start = performance.now();
  const sum = run();
  const elapsed = performance.now() - start;
  if (sum !== 44999850000) throw new Error(`wrong record sum: ${sum}`);
  return elapsed;
};
const drop = () => { let s = 0; for (let i = 0; i < 300000; i++) { const p = new P(i, 1); s += p.x; } return s; };
const store = () => { let s = 0; for (let i = 0; i < 300000; i++) { const p = new P(i, 1); kept = p; s += p.x; } return s; };
// Warm both paths before timing and alternate them across the same load window.
measure(drop);
measure(store);
let dropped = 1e9, stored = 1e9;
for (let i = 0; i < 9; i++) {
  dropped = Math.min(dropped, measure(drop));
  stored = Math.min(stored, measure(store));
}
console.log(dropped, stored);
'''


def remade():
    """Compare record reuse with retaining a reference across iterations."""
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
        source, program = Path(folder) / 'remade.ts', Path(folder) / 'remade'
        source.write_text(REMADE)
        run(loop_shapes.COMPILER, 'build', source, '--target', 'native', '-o', program, timeout=300)
        dropped, stored = map(float, run(program, timeout=300).split())
        print(f'record_shapes: dropped {dropped} ms, retained {stored} ms')
        # Without reuse both take the same time. Keeping one costs about 4.5 times as much.
        if not 0 < dropped * 3 < stored:
            sys.exit('record_shapes: expected dropped records to take less than a third of retained time')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=3)
    parser.add_argument('--seed', type=int, help='run only this seed')
    parser.add_argument('--spoil', action='store_true',
                        help='overwrite what would be used again, to see whether anything still reads it')
    args = parser.parse_args()
    if args.spoil:
        spoiling = ROOT / 'build/ziran-compile-spoil'
        subprocess.run(['make', '-s', str(spoiling.relative_to(ROOT))], cwd=ROOT, check=True)
        loop_shapes.COMPILER = str(spoiling)
    if args.seed is None:
        check('record-cases', SHOW + SHARED + CASES)
        if not args.spoil:
            remade()
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'records-{seed}', Records(seed).program())


if __name__ == '__main__':
    sys.exit(main())
