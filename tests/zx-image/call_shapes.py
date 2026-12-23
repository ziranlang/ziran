#!/usr/bin/env python3
"""Calls of methods, constructors and functions in loops against Node, as
TypeScript and as JavaScript, interpreted and as native binaries.

Native code has a second version of a small function that runs without a frame
and gives up at the first thing that is not the common case. It then undoes what
it wrote, and the ordinary call runs from the start. The programs here change
classes, parents, fields and arguments in the middle of such loops, and what
they leave behind must equal Node's.

    python3 tests/zx-image/call_shapes.py [--seeds 3] [--seed N] [--functions 12]
"""
import argparse
import random
import re
import sys

from loop_shapes import SHOW, SMALL, NUMBERS, check

# One loop per way out of a call, each run twice.
EXITS = '''class P {
  x: any; y: any;
  constructor(x: any, y: any) { this.x = x; this.y = y; }
  plus(k: any): any { return this.x + k; }
  move(k: any): any { this.x = this.x + k; this.y = this.y - k; return this; }
  add(o: any): any { return new P(this.x + o.x, this.y + o.y); }
  half(k: any): any { this.x = k; this.y = this.y / k.d; return this.y; }
  same(): any { return this; }
  put(a: any, i: any, v: any): any { a[i] = v; this.x = i; return a[i + 1].z; }
  pick(v: any): any { if (v > 3) return null; if (v > 2) return; if (v > 1) return "t"; return v === 1; }
  two(k: any): any { return this.plus(k) + this.plus(1); }
  deep(n: any): any { return n > 0 ? this.deep(n - 1) + 1 : 0; }
}
class Q { x: any = 5; plus(k: any): any { return k - this.x; } same(): any { return 7; } }
class R { plus: any = (k: any): any => k * 100; x: any = 1; }
class E { twice(k: any): any { return k + k; } }
class G { v: any = 2; get x(): any { return this.v; } set x(n: any) { this.v = n * 10; } plus(k: any): any { return this.x + k; } }
class F { a: any = 1; b: any; c: any = [this.a, 2]; constructor(b: any) { if (b) this.b = b; } sum(): any { return this.a + this.b + this.c[1]; } }
class T { x: any; constructor(x: any) { this.x = x; if (x === 3) throw new RangeError("three"); } plus(k: any): any { return this.x + k; } }

function plus(p: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s += p.plus(i); return s; }
function each(list: any, k: any): any { const out: any[] = []; for (let i = 0; i < list.length; i++) out[i] = list[i].plus(k); return out; }
function move(p: any, n: any): any { let q: any = p; for (let i = 0; i < n; i++) q = q.move(i); return [q === p, p.x, p.y]; }
function adds(a: any, b: any, n: any): any { let c: any = a; for (let i = 0; i < n; i++) c = c.add(b); return [c.x, c.y, c instanceof P, Object.keys(c)]; }
function makes(n: any): any { const out: any[] = []; for (let i = 0; i < n; i++) out[i] = new P(i, -i); return out; }
function halves(p: any, k: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s += p.half(k); return s; }
function puts(p: any, a: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s = p.put(a, i, i + 7); return s; }
function picks(p: any, n: any): any { const out: any[] = []; for (let i = 0; i < n; i++) out[i] = p.pick(i); return out; }
function twos(p: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s += p.two(i); return s; }
function deeps(p: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s += p.deep(i); return s; }
function fields(n: any): any { const out: any[] = []; for (let i = 0; i < n; i++) { const f = new F(i); f.c[1] = i; out[i] = f.sum(); } return out; }
function throws(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s = s + new T(i).plus(1); return s; }
function literals(n: any): any { let last: any = null; for (let i = 0; i < n; i++) last = pair(i, last); return last; }
function pair(a: any, b: any): any { return { a, b: b && b.a, c: [a, a + 1] }; }
function fewer(p: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s = p.plus(); return s; }
function more(p: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s += p.plus(i, 9, 9); return s; }
function change(p: any, n: any, at: any, what: any): any { let s: any = 0; for (let i = 0; i < n; i++) { if (i === at) what(p); s += p.plus(i); } return s; }
function builds(n: any, at: any, what: any): any { const out: any[] = []; for (let i = 0; i < n; i++) { if (i === at) what(); out[i] = new P(i, 1); } return out; }
let step: any = 2;
const scale = (v: any): any => v * step;
function scaled(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { s += scale(i); if (i === 4) step = 3; if (i === 6) step = "2"; } step = 2; return s; }
let half: any = (v: any): any => v / 2;
function halfs(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { s += half(i); if (i === 3) half = (v: any): any => v * 8; } half = (v: any): any => v / 2; return s; }
function adder(k: any): any { return (v: any): any => { k += v; return k; }; }
function capture(n: any): any { const f = adder(1); let s: any = 0; for (let i = 0; i < n; i++) s = f(i); return [s, f(0)]; }
function captured(p: any, n: any): any { let s: any = 0; const f = (v: any): any => p.plus(v) + s; for (let i = 0; i < n; i++) s = f(i); return s; }
function swap(a: any, i: any, j: any): any { const t = a[i]; a[i] = a[j]; a[j] = t; }
function reverse(a: any): any { for (let i = 0, j = a.length - 1; i < j; i++, j--) swap(a, i, j); return a; }
function store(a: any, i: any, v: any): any { a[i] = v; a[i + 1] = v + 1; return a[i].length; }
function stores(a: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s = store(a, i, i * 60); return [s, a]; }
function late(a: any, n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const v = tell(a, i); s = s + v; } return s; }
function orders(a: any, n: any, k: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const v = tell(a, i); if (v > k) s += 1; if (v <= k) s += 100; if (k < v) s += 1e4; if (v >= a[0]) s += 1e6; if (v === k) s += 1e8; if (v !== a[0]) s += 1e10; } return s; }
function tell(a: any, i: any): any { a[0] = i; return i === 5 ? "five" : i === 7 ? null : i; }

const frozen: any = Object.freeze(new P(1, 2)), own: any = new P(1, 2), bare: any = Object.create(new P(3, 4));
own.plus = (k: any): any => -k;
const plain: any = { x: 3, y: 1, plus(this: any, k: any): any { return this.x * k; }, move(this: any, k: any): any { this.x -= k; return this; } };
const old: any = P.prototype.plus;
const cases: any[] = [
  () => plus(new P(1, 2), 9), () => plus(new P(1.5, 2), 9), () => plus(new P("a", 2), 5), () => plus(new P(-0, 0), 1), () => plus(new Q(), 9), () => plus(new R(), 9), () => plus(new G(), 9), () => plus(own, 5), () => plus(bare, 5), () => plus(plain, 5), () => plus(frozen, 5), () => plus({}, 2), () => plus(null, 0), () => plus(null, 1), () => plus(new P(undefined, 1), 3), () => plus(new P(2147483647, 1), 4),
  () => each([new P(1, 2), new Q(), new P(3, 4), new R(), new G(), plain, own, new T(1)], 2), () => each([new P(1, 1), new P("b", 1), new P(null, 1), new P(true, 1)], 4), () => each([new P(1, 1), , new P(1, 1)], 1), () => each([new P(1, 1), 5], 1), () => each([new P(1, 1)], "k"),
  () => move(new P(1, 2), 9), () => move(new P(0.5, -0), 9), () => move(frozen, 3), () => move(new P("a", 2), 3), () => move(plain, 3), () => move(new P(2147483600, -2147483600), 30),
  () => adds(new P(1, 2), new P(3, 4), 9), () => adds(new P(1, 2), { x: "s", y: 1 }, 3), () => adds(new P(1, 2), {}, 3), () => adds(new P(1, 2), null, 2), () => adds(new P(1, 2), new G(), 2),
  () => makes(6), () => makes(0), () => halves(new P(1, 64), { d: 2 }, 5), () => halves(new P(1, 64), 5, 3), () => halves(new P(1, 64), null, 3), () => { const p = new P(1, 64); return [attempt(() => halves(p, undefined, 3)), p]; },
  () => { const p = new P(1, 2), a: any = [{ z: 1 }, { z: 2 }, { z: 3 }]; return [attempt(() => puts(p, a, 4)), p, a]; }, () => { const p = new P(1, 2), a: any = [1, 2, 3]; return [attempt(() => puts(p, a, 4)), p, a]; }, () => { const p = new P(1, 2), a = new Uint8Array([9, 9, 9]); return [attempt(() => puts(p, a, 5)), p, a]; },
  () => picks(new P(1, 1), 6), () => twos(new P(1, 1), 6), () => twos(new P("a", 1), 3), () => twos(own, 3), () => deeps(new P(1, 1), 9), () => attempt(() => new P(1, 1).deep(1e6)), () => fields(6), () => throws(3), () => throws(6), () => literals(5),
  () => fewer(new P(1, 1), 3), () => more(new P(1, 1), 3), () => scaled(9), () => halfs(8), () => capture(6), () => captured(new P(1, 1), 6), () => captured(new Q(), 6), () => reverse([1, "a", 3, null]), () => reverse([1, , 3]), () => reverse(new Uint8Array([1, 2, 3])), () => stores(new Uint8Array(6), 4), () => stores(new Uint8ClampedArray(6), 6), () => stores([], 4), () => stores([1, 2, 3, 4], 3), () => late([1], 6), () => late([1], 9), () => late(new Int8Array(1), 4), () => orders([1], 5, 3), () => orders([1], 9, 3), () => orders([1], 12, 6.5), () => orders([1], 9, "b"), () => orders(new Int8Array(1), 5, 2), () => orders([1], 9, null), () => orders([1], 9, NaN),
  () => change(new P(1, 1), 8, 4, (p: any) => { p.plus = (k: any) => k * 1000; }), () => change(new P(1, 1), 8, 4, (p: any) => { p.x = "s"; }), () => change(new P(1, 1), 8, 4, (p: any) => { delete p.x; }), () => change(new P(1, 1), 8, 4, (p: any) => { Object.setPrototypeOf(p, { plus: (k: any) => k * 1e6 }); }), () => change(new P(1, 1), 8, 4, (p: any) => { Object.setPrototypeOf(p, null); }), () => change(new P(1, 1), 8, 4, (p: any) => { Object.defineProperty(p, "x", { get: () => 50 }); }), () => change(new P(1, 1), 8, 4, (p: any) => { Object.defineProperty(p, "z", { get: () => 50 }); }),
  () => change(new P(1, 1), 8, 4, () => { (P.prototype as any).plus = function (this: any, k: any) { return this.x * 1000 + k; }; }), () => plus(new P(2, 2), 4), () => change(new P(1, 1), 8, 4, () => { (P.prototype as any).plus = old; }), () => change(new P(1, 1), 8, 4, () => { delete (P.prototype as any).plus; }), () => plus(new P(2, 2), 4), () => { (P.prototype as any).plus = old; return plus(new P(2, 2), 4); },
  () => change(new P(1, 1), 8, 4, () => { Object.defineProperty(P.prototype, "plus", { get: () => (k: any) => k * 7, configurable: true }); }), () => { Object.defineProperty(P.prototype, "plus", { value: old, writable: true, configurable: true }); return plus(new P(2, 2), 4); },
  () => change(new P(1, 1), 8, 4, () => { Object.setPrototypeOf(P.prototype, { late: 1 }); }), () => plus(new P(2, 2), 4), () => new (P as any)(1, 1).late,
  () => builds(5, 9, () => 0), () => builds(5, 2, () => { Object.defineProperty(P.prototype, "y", { set(this: any, v: any) { this.hidden = v + 1; }, get: () => 77, configurable: true }); }), () => makes(3), () => { delete (P.prototype as any).y; return makes(3); },
  () => builds(5, 2, () => { Object.defineProperty(P.prototype, "x", { value: 5, writable: false, configurable: true }); }), () => { delete (P.prototype as any).x; return makes(3); },
  () => builds(5, 2, () => { Object.defineProperty(Object.prototype, "y", { set(this: any, v: any) { this.top = v; }, configurable: true }); }), () => literals(2), () => { delete (Object.prototype as any).y; return makes(3); },
];
for (let i = 0; i < cases.length; i++) { const run = cases[i]; console.log(i, attempt(run), attempt(run)); }
'''

FIELDS = ['x', 'y', 'n']


class Calls:
    """Random classes with methods of the same names, and loops that call them."""

    def __init__(self, seed):
        self.rng = random.Random(seed)

    def pick(self, *choices):
        return self.rng.choice(choices)

    def value(self, names, calls, depth=0):
        """An expression over NAMES that may call one of CALLS."""
        kind = self.rng.random()
        if depth > 2 or kind < .35:
            return self.rng.choice(names * 3 + SMALL)
        if kind < .45 and calls:
            return self.call(names, calls, depth + 1)
        if kind < .5:
            return f'store[{self.rng.choice(names)}]'
        left, right = self.value(names, calls, depth + 1), self.value(names, calls, depth + 1)
        if kind < .56:
            return f'({left} {self.pick("&", "|", "^", "<<", ">>", ">>>")} {right})'
        if kind < .66:
            return f'(({left} as any) {self.pick("<", ">=", "===", "!==")} {right} ? {right} : {left})'
        if kind < .7:
            return f'Math.{self.pick("floor", "abs", "sqrt")}({left})'
        return f'({left} {self.pick("+", "+", "-", "*", "/", "%")} {right})'

    def call(self, names, calls, depth=0):
        name = self.rng.choice(calls)
        count = 2 if self.rng.random() < .9 else self.pick(0, 1, 3)
        # A function of numbers only gets numbers. One that a type promises, but that
        # is something else, stops the call.
        number = '+' if re.fullmatch(r't\d', name) else ''
        count = 2 if number else count
        given = ', '.join(f'{number}({self.value(names, [], depth + 1)} as any)' if number else
                          self.value(names, [], depth + 1) for _ in range(count))
        return f'({name} as any)({given})' if '.' not in name else f'({name.replace(".", " as any).", 1)}({given})'

    def body(self, this, names, calls, makes):
        """The statements of a method or function with the parameters p and q."""
        lines = []
        if self.rng.random() < .4:
            lines.append(f'let t: any = {self.value(names, calls)};')
            names = names + ['t']
        for _ in range(self.pick(0, 0, 1, 1, 2, 3)):
            kind = self.rng.random()
            if kind < .45 and this:
                lines.append(f'{this}.{self.rng.choice(FIELDS)} = {self.value(names, calls)};')
            elif kind < .65:
                lines.append(f'store[({self.rng.choice(names)}) {self.pick("& 7", "% 9")}] = {self.value(names, calls)};')
            elif kind < .85:
                lines.append(f'if (({self.value(names, [], 1)} as any) {self.pick("<", ">", "!==")} 2) return {self.result(this, names, calls, makes)};')
            elif 't' in names:
                lines.append(f't = {self.value(names, calls)};')
            else:
                lines.append('level = level + 1;')
        lines.append(f'return {self.result(this, names, calls, makes)};')
        return ' '.join(lines)

    def result(self, this, names, calls, makes):
        kind = self.rng.random()
        if kind < .1 and this:
            return this
        if kind < .2 and makes:
            return f'new {self.rng.choice(makes)}({self.value(names, calls)}, {self.value(names, [])})'
        if kind < .25:
            return self.pick('null', 'undefined', 'true', '"s"', 'store')
        if kind < .32:
            return f'{{ x: {self.value(names, calls)}, y: p, n: 1 }}'
        if kind < .36:
            return f'[{self.value(names, calls)}, p]'
        return self.value(names, calls)

    def class_text(self, name, older):
        fields = self.rng.sample(FIELDS, self.pick(2, 3, 3))
        sets = [f'this.{field} = {self.value(["p", "q"], [], 1)};' for field in fields]
        if self.rng.random() < .2:
            sets.insert(self.rng.randrange(len(sets)), f'if (p > {self.pick(3, 5)}) this.{self.rng.choice(FIELDS)} = q;')
        base = f' extends {self.rng.choice(older)}' if older and self.rng.random() < .25 else ''
        lines = [f'class {name}{base} {{']
        if not base:
            lines.append('  x: any; y: any; n: any;')
        lines.append(f'  constructor(p: any, q: any) {{ {"super(q, p); " if base else ""}{" ".join(sets)} }}')
        for index in range(4):
            if self.rng.random() < .85:
                calls = [f'this.m{k}' for k in range(index)] + ['f0']
                names = ['p', 'q'] + [f'this.{field}' for field in FIELDS]
                lines.append(f'  m{index}(p: any, q: any): any {{ {self.body("this", names, calls, older)} }}')
        return '\n'.join(lines + ['}'])

    def number(self, depth=0):
        """An expression over the numbers p, q and t."""
        kind = self.rng.random()
        if depth > 2 or kind < .3:
            return self.pick('p', 'q', 't', '1', '3', '0.5', '-0', '7')
        left, right = self.number(depth + 1), self.number(depth + 1)
        if kind < .4:
            return f'({left} {self.pick("&", "|", "^", "<<", ">>", ">>>")} {right})'
        if kind < .5:
            return f'(({left} as any) {self.pick("<", ">=", "===")} {right} ? {right} : {left})'
        return f'({left} {self.pick("+", "-", "*", "/", "%")} {right})'

    def number_text(self, name, older):
        """A function that only knows numbers."""
        lines = ['let t = 0.5;', f't = {self.number()};']
        if self.rng.random() < .3:
            lines.append(f'for (let i = 0; i < {self.pick(2, 5)}; i++) t = {self.number()};')
        if older and self.rng.random() < .6:
            lines.append(f't = t + {self.rng.choice(older)}({self.number(1)}, t);')
        if self.rng.random() < .3:
            lines.append(f'if ((t as any) > {self.pick(3, 5)}) return {self.number()};')
        return f'function {name}(p: number, q: number): number {{ {" ".join(lines)} return {self.number()}; }}'

    def user_text(self, name):
        """A function that calls the one it is given."""
        call = f'f({self.pick("s", "i", "v")}, {self.pick("v", "i", "1")})'
        lines = [f'let s: any = {self.pick("0", "v", "1")};', f'for (let i = 0; i < n; i++) {{ s = {call};']
        if self.rng.random() < .4:
            lines.append(f'if (i === {self.pick(1, 3)}) v = {self.pick("s", "7", "5", "2.5")};')
        if self.rng.random() < .3:
            lines.append(f'v = {call};')
        return f'function {name}(f: any, v: any, n: any): any {{ {" ".join(lines)} }} return [s, v]; }}'

    def change(self, classes):
        """Something that changes what a later call finds."""
        method, kind = f'm{self.rng.randrange(4)}', self.rng.random()
        parent = f'({self.rng.choice(classes)}.prototype as any)'
        if kind < .3:
            return f'{parent}.{method} = function (this: any, p: any, q: any): any {{ return p + 1000; }};'
        if kind < .45:
            return f'delete {parent}.{method};'
        if kind < .6:
            return f'r.{method} = (p: any, q: any): any => q;'
        if kind < .7:
            return f'Object.setPrototypeOf(r, {parent});'
        if kind < .8:
            return f'Object.defineProperty({parent}, "{method}", {{ get: () => (p: any): any => p, configurable: true }});'
        if kind < .9:
            return f'Object.defineProperty(r, "{self.rng.choice(FIELDS)}", {{ get: () => 4, configurable: true }});'
        return f'r.{self.rng.choice(FIELDS)} = {self.pick(*NUMBERS, "null", chr(34) + "s" + chr(34))};'

    def function(self, name, classes):
        names = ['i', 's', 'u', 'r.x', 'r.n', 'w.y']
        given = ['g', 'f0', 'f1', '(p: any, q: any): any => (p as any) * 2 + q',
                 '(p: any): any => { u = p; return s; }', '(p: any, q: any): any => r.m1(q, p)', 'null']
        calls = [f'{who}.m{k}' for who in ('r', 'r', 'w') for k in range(4)] + ['f0', 'f1', 'g', 't0', 't1', 't2']
        lines = [f'function {name}(list: any, a: any, count: any): any {{',
                 '  let s: any = 0, u: any = 1, r: any = list[0], w: any = list[list.length - 1];',
                 '  const g = (p: any, q: any): any => p + u;', '  for (let i = 0; i < count; i++) {']
        for _ in range(self.pick(1, 2, 3, 4)):
            kind = self.rng.random()
            if kind < .08:
                lines.append(f'    s = {self.pick("use0", "use1")}({self.pick("t0", "t1", "t2")}, +(s as any), 5)[0];')
            elif kind < .45:
                lines.append(f'    s {self.pick("=", "+=")} {self.call(names, calls)};')
            elif kind < .6:
                lines.append(f'    u = {self.value(names, calls)};')
            elif kind < .67:
                lines.append(f'    u = {self.pick("use0", "use1")}({self.rng.choice(given)}, {self.value(names, [])}, 5)'
                             f'[{self.pick(0, 0, 1)}];')
            elif kind < .78:
                lines.append(f'    r = {self.pick("list[i]", "list[i % list.length]", self.call(names, calls))} || r;')
            elif kind < .9:
                lines.append(f'    w = new {self.rng.choice(classes)}({self.value(names, [])}, {self.value(names, [])});')
            else:
                lines.append(f'    a[i] = {self.call(names, calls)};')
        if self.rng.random() < .5:
            lines.append(f'    if (i === {self.pick(2, 4, 6)}) {{ {self.change(classes)} }}')
        lines += ['  }', '  return [s, u, r, w];', '}']
        for _ in range(3):
            who = ', '.join(f'new {self.rng.choice(classes)}({self.rng.choice(SMALL)}, {self.rng.choice(NUMBERS)})'
                            for _ in range(self.pick(1, 2, 4)))
            store = self.pick('[1, 2, 3]', '[]', 'new Uint8Array([1, 2, 3, 4])', '[1, null, "a"]', 'new Float64Array(3)')
            lines += ['{', f'  const list: any = [{who}], a: any = {store};', '  let out = "";',
                      f'  for (let q = 0; q < 3; q++) out += attempt(() => {name}(list, a, {self.pick(0, 3, 8, 8, 9)}));',
                      f'  console.log("{name}", out, show(list), show(a), show(store), show(level));',
                      '  level = 3; store.length = 0; store.push(5, 6, 7);', '}']
        return '\n'.join(lines)

    def program(self, functions):
        classes, text = [], [SHOW, 'let level: any = 3;']
        names = ['p', 'q', 'level']
        text.append('const store: any = [5, 6, 7];')
        text.append(f'function f0(p: any, q: any): any {{ {self.body("", names, [], [])} }}')
        text.append(f'function f1(p: any, q: any): any {{ {self.body("", names, ["f0"], [])} }}')
        for index in range(3):
            text.append(self.number_text(f't{index}', [f't{k}' for k in range(index)]))
        text += [self.user_text('use0'), self.user_text('use1')]
        for index in range(self.pick(2, 3, 4)):
            text.append(self.class_text(f'C{index}', classes))
            classes = classes + [f'C{index}']
        text += [self.function(f'run{index}', classes) for index in range(functions)]
        return '\n'.join(text) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=3)
    parser.add_argument('--seed', type=int, help='run only this seed')
    parser.add_argument('--functions', type=int, default=12)
    args = parser.parse_args()
    if args.seed is None:
        check('call-exits', SHOW + EXITS)
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'calls-{seed}', Calls(seed).program(args.functions))


if __name__ == '__main__':
    sys.exit(main())
