#!/usr/bin/env python3
"""Records of one shape share their field names. A change of one record's names must
not reach another: the programs here add, delete, replace and define fields of
records that share theirs, collect in between and compare every record with Node.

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
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'names-{seed}', Names(seed).program())


if __name__ == '__main__':
    sys.exit(main())
