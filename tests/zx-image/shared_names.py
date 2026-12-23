#!/usr/bin/env python3
"""Records of one shape share their field names. A change of one record's names must
not reach another: the programs here add, delete, replace and define fields of
records that share theirs, collect in between and compare every record with Node.
One program replaces values of all kinds and sizes at random and checks that each
keeps what it holds.

    python3 tests/zx-image/shared_names.py [--seeds 3] [--seed N]
"""
import argparse
import random
import sys

from loop_shapes import SHOW, check

CASES = '''class A { a: any = 1; b: any = 2; }
class B extends A { c: any = 3; }
const waste = (n: any): any => { let k: any = 0; for (let i = 0; i < n; i++) k += [i, { i }].length; return k; };
const two = (x: any): any => ({ a: x, b: x + 1 }), many = (x: any): any => ({ a: x, b: 2, c: 3, d: 4, e: 5, f: 6, g: 7, h: 8, i: 9 });
const long = (x: any): any => ({ a: x, b: 2, c: 3, d: 4, e: 5, f: 6, g: 7, h: 8, i: 9, j: 10, k: 11, l: 12, m: 13, n: 14, o: 15, p: 16, q: 17, r: 18 });
const three = (make: any, change: any): any => { const p = make(1), q = make(2), r = make(3); change(q); waste(3000); const s = make(4); return [p, q, r, s, Object.keys(q).join()]; };
const changes: any[] = [
  (o: any) => { o.z = 1; }, (o: any) => { delete o.a; }, (o: any) => { delete o.a; o.a = 5; }, (o: any) => { delete o.b; delete o.a; o.x = 1; o.y = 2; o.z = 3; }, (o: any) => { delete o.nothing; o.a = 7; }, (o: any) => { for (let i = 0; i < 30; i++) o["k" + i] = i; }, (o: any) => { for (let i = 0; i < 30; i++) o["k" + i] = i; for (let i = 0; i < 29; i++) delete o["k" + i]; delete o.a; },
  (o: any) => { Object.defineProperty(o, "a", { get: () => 9, enumerable: true, configurable: true }); }, (o: any) => { Object.defineProperty(o, "z", { value: 9, enumerable: false }); }, (o: any) => { Object.assign(o, { b: 0, z: 1 }); }, (o: any) => { Object.freeze(o); try { o.z = 1; } catch { waste(1); } try { delete o.a; } catch { waste(1); } }, (o: any) => { Object.setPrototypeOf(o, { z: 5 }); o.z = 6; },
  (o: any) => { o[1] = "one"; o[0] = "zero"; }, (o: any) => { o[Symbol.iterator] = 1; }, (o: any) => { o.__proto__ = { z: 5 }; }, (o: any) => { waste(5000); o.z = two(1); waste(5000); o.z.y = 1; }, (o: any) => { Reflect.deleteProperty(o, "b"); Reflect.set(o, "w", 1); }, (o: any) => { o["a" + ""] = 3; o["" + "z"] = 4; },
];
const cases: any[] = [
  ...changes.map((change: any) => (): any => three(two, change)), ...changes.map((change: any) => (): any => three(() => new B(), change)), ...changes.map((change: any) => (): any => three(many, change)), ...changes.map((change: any) => (): any => three(long, change)),
  () => { const a: any = []; for (let i = 0; i < 5000; i++) { a.push(two(i)); if (i % 3 === 0) a[i].z = i; if (i % 5 === 0) delete a[i].a; } waste(20000); let s: any = ""; for (let i = 0; i < 5000; i += 501) s += JSON.stringify(a[i]); return s; },
  () => [1, 2, 3].map((k: any) => ({ ["f" + k]: k, [k]: "f" })), () => { const a: any = []; for (let i = 0; i < 600; i++) a.push({ ["f" + i % 7]: i, g: 1 }); waste(9000); return a.slice(0, 9).concat(a.slice(590)); },
  () => { const a = JSON.parse('[{"x":1,"y":2},{"x":3,"y":4},{"y":5,"x":6},{"x":7,"x":8},{"x":9,"y":1}]'); delete a[1].x; a[0].z = 1; return a; }, () => { const rows = "abc".split("").map((c: any) => ({ key: c, n: c.charCodeAt(0) })); for (const r of rows as any) r[r.key] = r.n; return rows; },
  () => { const { a, ...rest } = many(1), { b, ...less } = rest; delete less.c; return [a, b, rest, less, { ...two(1), a: 5, z: 1 }]; }, () => structuredClone([two(1), two(2)]), () => { const p = two(1), q = { ...p }; delete q.a; return [p, q]; }, () => Object.fromEntries([["a", 1], ["b", 2]]), () => Object.entries(two(1)).flat(),
  () => { const it = [two(1), two(2)][Symbol.iterator](), f: any = it.next(), g: any = it.next(); delete f.done; f.more = 1; return [f, g, it.next()]; }, () => { const m = "ab".match(/(?<x>a)(?<y>b)/) as any; delete m.groups.x; return [m.groups, ("ab".match(/(?<x>a)(?<y>b)/) as any).groups]; }, () => { const d = Object.getOwnPropertyDescriptor(two(1), "a") as any; delete d.writable; return [d, Object.getOwnPropertyDescriptor(two(1), "b")]; },
];
for (let i = 0; i < cases.length; i++) { const run = cases[i]; console.log(i, attempt(run), attempt(run)); }
'''

CHURN = '''let seed = 7;
const next = (n: any): any => { seed = (Math.imul(seed, 1103515245) + 12345) & 0x7fffffff; return (seed >> 8) % n; };
class P { x: any; y: any; constructor(x: any, y: any) { this.x = x; this.y = y; } sum(): any { return this.x + this.y; } }
const make = (kind: any, v: any): any => {
  switch (kind) {
    case 0: return { v };
    case 1: return new P(v, 1);
    case 2: return { v, a: 1, b: 2, c: v, d: "d" + v };
    case 3: return [v];
    case 4: return [v, 1, 2, 3, 4, 5, 6, v];
    case 5: { const a: any = []; for (let i = 0; i < v % 40; i++) a.push(v + i); return a; }
    case 6: return "text " + v;
    case 7: { let t: any = ""; for (let i = 0; i < v % 90; i++) t += String.fromCharCode(97 + (v + i) % 26); return t; }
    case 8: { const m: any = new Map(); for (let i = 0; i < v % 9; i++) m.set("k" + i, { i, v }); return m; }
    case 9: return new Uint16Array(v % 700).fill(v % 60000);
    case 10: return (k: any): any => [v, k];
    case 11: { const o: any = {}; for (let i = 0; i < v % 24; i++) o["f" + i] = v - i; return o; }
    case 12: { const o: any = { v, w: v }; if (v % 2) delete o.v; else o.u = [v]; return o; }
    case 13: return [[v], [[v]], { v: { v: [v] } }];
    default: return [];
  }
};
const tell = (kind: any, x: any): any => kind === 8 ? [...x].map((e: any) => e[0] + e[1].i + e[1].v).join() : kind === 9 ? x.length + ":" + (x[0] ?? 0) + ":" + (x[x.length - 1] ?? 0) : kind === 10 ? x(3).join() : kind === 1 ? "P" + x.sum() : JSON.stringify(x);
function churn(size: any, rounds: any, kinds: any): any {
  const pool: any = [], notes: any = [];
  for (let i = 0; i < size; i++) { const k = next(kinds), v = next(100000); pool.push(make(k, v)); notes.push([k, tell(k, make(k, v))]); }
  let wrong = 0, h = 0;
  for (let r = 0; r < rounds; r++) {
    const i = next(size), n = notes[i];
    if (tell(n[0], pool[i]) !== n[1]) wrong++;
    const k = next(kinds), v = next(100000);
    pool[i] = make(k, v); notes[i] = [k, tell(k, make(k, v))]; h = (Math.imul(h, 31) + n[1].length) | 0;
    if (r % 977 === 0) for (let j = 0; j < 300; j++) make(next(kinds), j);
  }
  for (let i = 0; i < size; i++) { if (tell(notes[i][0], pool[i]) !== notes[i][1]) wrong++; h = (Math.imul(h, 31) + notes[i][1].length) | 0; }
  return [wrong, h];
}
console.log(attempt(() => churn(50, 20000, 15)), attempt(() => churn(3000, 30000, 15)), attempt(() => churn(20000, 20000, 8)), attempt(() => churn(1, 9000, 5)));
'''


def crowd():
    """More small functions that make lists and records of all lengths than the runner remembers at once."""
    makers, uses = [], []
    for i in range(200):
        n = i * 7 % 13
        if i % 3:
            made = '[' + ', '.join(['x', '1', '"t"', 'x + 1'][k % 4] for k in range(n)) + ']'
        else:
            made = '{ ' + ', '.join(f'{"abcdefghijklm"[(k + i % 5) % 13]}: {["x", k, "x * 2"][k % 3]}' for k in range(n)) + ' }'
            made = f'({made})'
        makers.append(f'const f{i} = (x: any): any => {made};')
        uses.append(f'f{i}')
    return SHOW + '\n'.join(makers) + '''
const all: any = [''' + ', '.join(uses) + '''];
const kept: any = [];
for (let round = 0; round < 9; round++) for (let i = 0; i < all.length; i++) { const f = all[(i * (round + 1)) % 200]; kept.push([f(i), f(round), f(1)]); }
let total = 0;
for (let i = 0; i < 90000; i++) total += Object.keys(all[i % 200](i)).length;
console.log(total);
for (let i = 0; i < kept.length; i++) console.log(show(kept[i]));
'''


class Names:
    """Random changes of records that a few functions made."""

    def __init__(self, seed):
        self.rng = random.Random(seed)

    def pick(self, *choices):
        return self.rng.choice(choices)

    def name(self):
        return self.pick(*'abcdefgh')

    def shape(self, index):
        names = self.rng.sample('abcdefghijklmnopqrst', self.pick(1, 2, 3, 4, 5, 8, 9, 16, 17))
        fields = ', '.join(f'{n}: {self.pick("x", "x + 1", "[x]", "null", "n")}' for n in names)
        return f'const make{index} = (x: any, n: any): any => ({{ {fields} }});'

    def step(self, shapes):
        name, at = self.name(), self.pick('i % k', 'k - 1', '0', '(i * 7) % k')
        return self.pick(
            f'a[{at}] = make{self.rng.randrange(shapes)}(i, a[0]);', f'a[{at}] = make{self.rng.randrange(shapes)}(i, i);',
            f'a[{at}].{name} = i;', f'delete a[{at}].{name};', f'a[{at}]["{name}" + i % 3] = i;', f'a[{at}].{name} = a[{at}].{self.name()};',
            f'a[{at}] = {{ ...a[{at}], {name}: i }};', f'a[{at}] = JSON.parse(JSON.stringify({{ {name}: i, {self.name()}2: 1 }}));',
            f'Object.defineProperty(a[{at}], "{name}", {{ value: i, configurable: true, writable: true, enumerable: {self.pick("true", "false")} }});',
            f'if (i % 9 === 4) for (let j = 0; j < 700; j++) make{self.rng.randrange(shapes)}(j, 0);')

    def program(self):
        shapes = 5
        return '\n'.join([
            SHOW, *(self.shape(i) for i in range(shapes)),
            *(f'function f{f}(k: any, n: any): any {{ const a: any = []; for (let i = 0; i < k; i++) a.push(make{f % shapes}(i, 0)); '
              f'for (let i = 0; i < n; i++) {{ {" ".join(self.step(shapes) for _ in range(self.pick(2, 4, 6)))} }} '
              'return a.map((o: any) => Object.keys(o).join() + " " + Object.keys(o).map((q: any) => typeof o[q] === "object" ? "o" : String(o[q])).join()).join("|"); }\n'
              f'console.log({f}, attempt(() => f{f}(3, 5)), attempt(() => f{f}(9, 200)));' for f in range(20))]) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=3)
    parser.add_argument('--seed', type=int, help='run only this seed')
    args = parser.parse_args()
    if args.seed is None:
        check('shared-names', SHOW + CASES)
        check('churn', SHOW + CHURN)
        check('crowd', crowd())
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'names-{seed}', Names(seed).program())


if __name__ == '__main__':
    sys.exit(main())
