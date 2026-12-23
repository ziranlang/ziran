#!/usr/bin/env python3
"""Captured variables and closures made in loops against Node, as TypeScript and as
JavaScript, interpreted and as native binaries.

Native loops and small functions make closures and the cells of captured variables
themselves, and read and assign such variables where they are. The programs here share
variables between closures, make them anew for each turn, keep closures for later,
collect in between and assign variables of modules in the middle of loops.

    python3 tests/zx-image/closure_shapes.py [--seeds 3] [--seed N]
"""
import argparse
import random
import sys

from loop_shapes import SHOW, SMALL, check

CASES = '''const waste = (n: any): any => { let k: any = 0; for (let i = 0; i < n; i++) k += [i, { i }].length; return k; };
const adds = (k: any): any => (v: any): any => v + k;
const counter = (c: any): any => (): any => ++c;
const pair = (v: any): any => [(): any => v, (n: any): any => { v = n; }, (): any => ++v];
const nested = (a: any): any => (b: any): any => (c: any): any => [a, b, c].join();
const chosen = (k: any): any => { if (k % 3 === 0) return (v: any): any => v + k; if (k % 3 === 1) return (v: any): any => v * k; return null; };
const shared = (k: any): any => { let n = k; const up = (): any => { n += 2; return n; }, both = (): any => up() + n; return both; };
const own = (a: any, b: any): any => { a = b; const f = (): any => a; b = 9; a += 1; return [f, a, b]; };
const early = (k: any): any => { const f = (): any => late; let late: any = k; const r = f(); late = r + 1; return f; };
const itself = (n: any): any => { const f = (k: any): any => k <= 0 ? n : f(k - 1) + 1; return f; };
let total: any = 0, step: any = 1, last: any = null;
const count = (v: any): any => { total = total + v * step; return total; };
class Box { v: any; constructor(v: any) { this.v = v; } get(): any { return (): any => this.v; } set(n: any): any { const old = this.v; this.v = n; return (): any => [old, this.v].join(); } }

function sums(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s = adds(i)(s) % 1000003; return s; }
function counts(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const g = counter(i); g(); s += g(); } return s; }
function inside(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const g = (v: any): any => v + i; s = g(s); } return s; }
function kept(n: any): any { const all: any = []; for (let i = 0; i < n; i++) all.push((): any => i); return all.map((f: any): any => f()); }
function moved(n: any): any { const all: any = []; for (let i = 0; i < n; i++) { all.push((): any => i); if (i % 4 === 1) i++; } return all.map((f: any): any => f()); }
function changed(n: any): any { const all: any = []; for (let i: any = 0; i < n; i++) { let k: any = i * 2; all.push((v: any): any => { k += v; return k; }); k = k + 1; } return all.map((f: any): any => f(1) * 100 + f(0)); }
function outer(n: any): any { let s: any = 0; const add = (v: any): any => { s += v; return s; }; for (let i = 0; i < n; i++) { add(i); if (s > 40) s = s - 40; } return s; }
function outer2(n: any): any { let s: any = 0, t: any = 0; const add = (v: any): any => { s += v; }; for (let i = 0; i < n; i++) { t += s; add(i); t = t + s; } return [s, t]; }
function kinds(n: any): any { let s: any = 0; const put = (v: any): any => { s = v; }; const out: any = []; for (let i = 0; i < n; i++) { put(i === 5 ? "five" : i === 7 ? null : i / 2); out.push(s); if (typeof s === "number") s = s + 1; } return out; }
function pairs(n: any): any { const out: any = []; for (let i = 0; i < n; i++) { const p = pair(i); p[1](p[0]() + 0.5); p[2](); out.push(p[0]()); } return out; }
function picks(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const f = chosen(i); if (f) s += f(i); } return s; }
function throws(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s += chosen(i)(i); return s; }
function sharing(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { const f = shared(i); s += f() + f(); } return s; }
function owns(n: any): any { const out: any = []; for (let i = 0; i < n; i++) { const o = own(i, i * 2); out.push(o[0]() + o[1] + o[2]); } return out; }
function earlies(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s += early(i)(); return s; }
function selves(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) s += itself(i)(3); return s; }
function boxes(n: any): any { const out: any = []; for (let i = 0; i < n; i++) { const b = new Box(i), g = b.get(), f = b.set(i + 1); b.v += 1; out.push(g() + ":" + f()); } return out; }
function globals(n: any): any { total = 0; step = 1; for (let i = 0; i < n; i++) { count(i); if (i === 4) step = 3; if (total > 50) total = total - 50; } return [total, step]; }
function sees(n: any): any { total = 0; step = 1; const out: any = []; for (let i = 0; i < n; i++) { const before = total; count(i); out.push(total - before); if (i === 3) step = "2"; if (i === 5) total = "t"; } step = 1; return out; }
function lasts(n: any): any { last = null; for (let i = 0; i < n; i++) { const old = last; last = { i, old: old && old.i }; } return last; }
function drops(n: any): any { let f: any = null; for (let i = 0; i < n; i++) { const g: any = f; f = (): any => [i, g ? 1 : 0].join(); } return f(); }
function chained(n: any): any { let f: any = (): any => 0; for (let i = 0; i < n; i++) { const g = f; f = (): any => g() + i; } return f(); }
function loops(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) { let k: any = 0; const up = (): any => { k += i; }; for (let j = 0; j < 4; j++) up(); s += k; } return s; }
function each(n: any): any { let s: any = 0; for (let i = 0; i < n; i++) [1, 2, 3].forEach((x: any): any => { s += x * i; }); return s; }
function named(n: any): any { const out: any = []; for (let i = 0; i < n; i++) { const f: any = function (): any { return i; }; f.note = i * 2; out.push([f(), f.note, Object.keys(f).join()]); } return out; }

const cases: any[] = [
  () => sums(9), () => sums(3000), () => counts(9), () => counts(3000), () => inside(9), () => inside(3000), () => kept(9), () => moved(12), () => changed(9), () => outer(30), () => outer2(12), () => kinds(12), () => pairs(6), () => picks(12), () => throws(2), () => throws(5), () => sharing(12), () => owns(6), () => earlies(9), () => selves(9), () => boxes(6), () => globals(20), () => sees(9), () => lasts(6), () => drops(9), () => chained(90), () => loops(9), () => each(20), () => named(4),
  () => { const all = kept(4000); return [all.length, all[0], all[3999]]; }, () => { const f: any = []; for (let i = 0; i < 6000; i++) { f.push(counter(i)); if (i % 700 === 0) waste(9000); } let s: any = 0; for (let i = 0; i < 6000; i++) { f[i](); s += f[i]() - i; } return s; },
  () => nested(1)("b")(null), () => [adds("a")("b"), adds(1)("b"), adds(null)(undefined), adds(-0)(-0), adds(2147483647)(1)], () => [1, 2, 3].map((v: any): any => adds(4)(v)), () => { const f = adds(1), g = adds(1); return [f === g, f === f, typeof f, f.length, String(f).length > 3]; },
];
for (let i = 0; i < cases.length; i++) { const run = cases[i]; console.log(i, attempt(run), attempt(run)); }

let sum: any = 0, seen: any = "", list: any = [];
for (let i = 0; i < 2000; i++) sum += i % 7;
console.log(sum);
for (let i = 0; i < 40; i++) { sum = i === 20 ? "s" : typeof sum === "string" ? 5 : sum + 0.5; seen = seen + (typeof sum)[0]; }
console.log(sum, seen);
for (let i = 0; i < 9; i++) { list.push((): any => i + sum); sum += 1; }
console.log(list.map((f: any): any => f()).join());
for (let i = 0; i < 9; i++) { total = i; count(i); sum = total; list[i] = sum; }
console.log(list.join(), total);
'''


class Closures:
    """Random functions that capture, assign and hand on variables, and loops over them."""

    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.made = 0

    def pick(self, *choices):
        return self.rng.choice(choices)

    def value(self, names, depth=0):
        if depth > 2 or self.rng.random() < .4:
            return self.rng.choice(names * 3 + SMALL)
        left, right = self.value(names, depth + 1), self.value(names, depth + 1)
        if self.rng.random() < .2:
            return f'(({left} as any) {self.pick("<", ">=", "===")} {right} ? {right} : {left})'
        return f'({left} {self.pick("+", "+", "-", "*", "%", "|", "/")} {right})'

    def closure(self, names, depth):
        """A function that reads and may assign what is around it."""
        inner = names + [f'p{depth}']
        lines = []
        for _ in range(self.pick(0, 0, 1, 1, 2)):
            lines.append(f'{self.rng.choice(names)} = {self.value(inner)};')
        if self.rng.random() < .2:
            lines.append(f'if (({self.value(inner, 1)} as any) {self.pick("<", "!==")} 3) return {self.value(inner)};')
        result = self.closure(inner, depth + 1) if depth < 3 and self.rng.random() < .25 else self.value(inner)
        return f'(p{depth}: any): any => {{ {" ".join(lines)} return {result}; }}'

    def maker(self, i):
        """A function that makes a closure over its parameters and variables."""
        names, lines = ['a', 'b'], []
        for n in range(self.pick(0, 1, 1, 2)):
            lines.append(f'let v{n}: any = {self.value(names)};')
            names = names + [f'v{n}']
        lines.append(f'const f = {self.closure(names + ["shared", "level"], 0)};')
        for _ in range(self.pick(0, 1, 1, 2)):
            lines.append(self.pick(f'{self.rng.choice(names)} = {self.value(names)};', f'f({self.value(names)});'))
        given = self.pick('f', 'f', 'f', f'[f, (): any => {self.rng.choice(names)}]')
        return f'const m{i} = (a: any, b: any): any => {{ {" ".join(lines)} return {given}; }};'

    def loop(self, i, makers):
        names, lines, body = ['n', 's', 'i'], [], []
        body.append(f'const k: any = {self.value(names)};')
        for _ in range(self.pick(1, 2, 3)):
            kind, m = self.rng.random(), self.rng.randrange(makers)
            n, self.made = self.made, self.made + 1
            if kind < .4:
                body.append(f'const g{n} = m{m}({self.value(names + ["k"])}, i); s = call(g{n}, {self.value(names + ["k"])});')
            elif kind < .6:
                body.append(f'let w{n}: any = {self.value(names)}; const h{n} = {self.closure([f"w{n}", "s", "shared"], 0)}; s = call(h{n}, i); w{n} = {self.value(names)}; h{n}(k);'
                            + (f' kept.push(h{n});' if self.rng.random() < .5 else ''))
            elif kind < .75:
                body.append(f'shared = {self.value(names + ["shared", "level"])};')
            elif kind < .9:
                body.append(f's = add(k); level = level + 1;')
            else:
                body.append(f'if (({self.value(names, 1)} as any) === {self.rng.choice(SMALL)}) waste(300);')
        body.append('s = tidy(s); shared = tidy(shared);')
        lines.append(f'function l{i}(n: any): any {{ let s: any = {self.rng.choice(SMALL)}; const kept: any = []; const add = (v: any): any => {{ s = s + v; return s; }}; '
                     f'for (let i = 0; i < {self.pick(7, 12, 25)}; i++) {{ {" ".join(body)} }} return [s, shared, level, kept.map((f: any): any => tidy(f(1)))]; }}')
        return lines[0]

    def program(self):
        makers, loops = 6, 6
        lines = [SHOW, 'let shared: any = 1, level: any = 0;',
                 'const waste = (n: any): any => { let k: any = 0; for (let i = 0; i < n; i++) k += [i, { i }].length; return k; };',
                 # Texts and large numbers would only grow from turn to turn.
                 'const tidy = (v: any): any => typeof v === "function" ? tidy(v(2)) : typeof v === "string" ? v.slice(0, 9) : typeof v === "number" && !(v < 1e9 && v > -1e9) ? 3 : v;',
                 'const call = (f: any, v: any): any => Array.isArray(f) ? [tidy(f[0](v)), tidy(f[1]())].length + tidy(f[1]()) : tidy(f(v));']
        lines += [self.maker(i) for i in range(makers)]
        lines += [self.loop(i, makers) for i in range(loops)]
        for i in range(loops):
            for given in self.rng.sample(SMALL, 3):
                lines.append(f'console.log({i}, attempt(() => l{i}({given})));')
        lines.append(f'let top: any = 0; for (let i = 0; i < 90; i++) {{ top = tidy({self.value(["top", "i", "shared"])}); shared = tidy({self.value(["top", "shared"])}); }} console.log(show(top), show(shared));')
        return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=3)
    parser.add_argument('--seed', type=int, help='run only this seed')
    args = parser.parse_args()
    if args.seed is None:
        check('closure-cases', SHOW + CASES)
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'closures-{seed}', Closures(seed).program())


if __name__ == '__main__':
    sys.exit(main())
