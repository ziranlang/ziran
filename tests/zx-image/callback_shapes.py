#!/usr/bin/env python3
"""Functions passed to methods of arrays against Node, as TypeScript and as
JavaScript, interpreted and as native binaries.

The runner calls a small function that native code passes to `map`, `sort` and the
like without a frame. Such a call does all its work or none, and then the ordinary
one runs. The programs here pass values, change the array and throw in the middle.

    python3 tests/zx-image/callback_shapes.py [--seeds 3] [--seed N] [--functions 14]
"""
import argparse
import random
import sys

from loop_shapes import SHOW, check

CASES = '''let total: any = 0, seen: any = [];
const list = (): any => { const a: any = []; for (let i = 0; i < 9; i++) a.push({ id: i, key: "k" + (i * 5) % 7, n: i * 1.5 }); return a; };
const mixed = (): any => [3, "10", null, 2.5, undefined, true, "b", -0, NaN, [1], "a"];
const holes = (): any => [1, , 3, , 5];
const numbers = (): any => [5, 1, 4, 1, 5, 9, 2, 6, 5, 3, 5, -0, 0, 1e300, -7.5];
const words = (): any => ["pear", "apple", "fig", "", "apple", "z", "Zebra", "\\u00e9t\\u00e9", "et\\u00e9", "aa", "a"];
const each = (make: any, run: any): any => { const a = make(); return [attempt(() => run(a)), a]; };
function counter(): any { let c: any = 0; return { add: (v: any): any => { c += v; }, get: (): any => c }; }
function limits(a: any, low: any, high: any): any { return a.filter((v: any): any => v >= low && v < high); }
const cases: any[] = [
  () => each(numbers, (a: any) => a.map((v: any) => v * 2)), () => each(mixed, (a: any) => a.map((v: any) => v * 2)), () => each(mixed, (a: any) => a.map((v: any) => v + 1)), () => each(holes, (a: any) => a.map((v: any) => v * 2)),
  () => each(list, (a: any) => a.map((v: any) => v.n)), () => each(mixed, (a: any) => a.map((v: any) => v.length)), () => each(list, (a: any) => a.map((v: any) => ({ a: v.id, b: [v.key] }))), () => each(list, (a: any) => a.map((v: any, i: any) => v.id - i)), () => each(list, (a: any) => a.map((v: any, i: any, all: any) => all[i] === v)), () => each(list, (a: any) => a.map((v: any, i: any, all: any, more: any) => more)),
  () => each(numbers, (a: any) => a.filter((v: any) => v > 3)), () => each(words, (a: any) => a.filter((v: any) => v > "b")), () => each(mixed, (a: any) => a.filter((v: any) => v)), () => each(mixed, (a: any) => a.filter((v: any) => v > 1)), () => each(holes, (a: any) => a.filter(() => true)), () => each(list, (a: any) => a.filter((v: any) => v.key === "k3").length), () => each(list, (a: any) => a.filter((v: any) => v.key < "k3").length),
  () => limits(numbers(), 1, 5), () => limits(words(), "a", "f"), () => limits(mixed(), 0, 3), () => limits(holes(), 0, 4),
  () => each(numbers, (a: any) => a.reduce((p: any, v: any) => p + v)), () => each(numbers, (a: any) => a.reduce((p: any, v: any) => p + v, 100)), () => each(mixed, (a: any) => a.reduce((p: any, v: any) => p + v)), () => each(words, (a: any) => a.reduceRight((p: any, v: any) => p + v)), () => each(numbers, (a: any) => a.reduceRight((p: any, v: any, i: any) => p - v * i, 0)), () => [].reduce((p: any, v: any) => p + v, 7), () => ([] as any).reduce((p: any, v: any) => p + v), () => each(holes, (a: any) => a.reduce((p: any, v: any) => p + v)), () => each(numbers, (a: any) => a.reduce((p: any, v: any) => v > p ? v : p)), () => each(words, (a: any) => a.reduce((p: any, v: any) => v > p ? v : p)),
  () => each(numbers, (a: any) => [a.some((v: any) => v > 8), a.some((v: any) => v > 1e301), a.every((v: any) => v >= 0), a.every((v: any) => v > -8)]), () => each(holes, (a: any) => [a.some((v: any) => v === undefined), a.every((v: any) => v > 0), a.find((v: any) => v === undefined), a.findIndex((v: any) => v === undefined), a.findLast((v: any) => v < 5), a.findLastIndex((v: any) => v === undefined)]),
  () => each(list, (a: any) => [a.find((v: any) => v.id === 4), a.findIndex((v: any) => v.id === 40), a.findLast((v: any) => v.n < 5), a.findLastIndex((v: any) => v.key === "k0")]), () => each(mixed, (a: any) => a.find((v: any) => v.x)), () => each(mixed, (a: any) => a.findIndex((v: any) => v === "b")),
  () => { total = 0; return [each(numbers, (a: any) => a.forEach((v: any) => { total += v; })), total]; }, () => { total = 0; return [each(mixed, (a: any) => a.forEach((v: any) => { total += v; })), total]; }, () => { total = 1; return [each(mixed, (a: any) => a.forEach((v: any) => { total = v; v.x; })), total]; }, () => { const c = counter(); numbers().forEach(c.add); words().forEach(c.add); return c.get(); },
  () => { let last: any = null, count: any = 0; const a = list(); a.forEach((v: any) => { last = v; count++; }); return [last === a[8], count]; }, () => { let count: any = 0; const r = attempt(() => mixed().forEach((v: any) => { count = count + 1; v.y.z; })); return [r, count]; }, () => { let a: any = 1, b: any = 2; numbers().forEach((v: any) => { a = v; b = a; }); return [a, b]; }, () => { let a: any = 1, b: any = 2; numbers().forEach(() => { const t = a; a = b; b = t; }); return [a, b]; },
  () => each(list, (a: any) => a.forEach((v: any) => { v.n = v.n + 1; v.id = -v.id; })), () => each(() => [{ n: 1, o: { x: 1 } }, { n: 2 }, { n: 3, o: { x: 3 } }], (a: any) => a.forEach((v: any) => { v.n = 0; v.o.x = 9; })), () => each(numbers, (a: any) => a.forEach((v: any, i: any, all: any) => { all[i] = v + i; })), () => each(numbers, (a: any) => a.forEach((v: any, i: any, all: any) => { all[14 - i] = v; })),
  () => each(numbers, (a: any) => a.map((v: any, i: any) => { if (i === 2) a.length = 4; return v; })), () => each(numbers, (a: any) => a.map((v: any, i: any) => { if (i < 3) a.push(v * 100); return v; })), () => each(numbers, (a: any) => a.filter((v: any, i: any) => { if (i === 2) a.shift(); return v > 2; })), () => each(numbers, (a: any) => a.forEach((v: any, i: any) => { if (i === 2) delete a[4]; seen = v; })),
  () => each(numbers, (a: any) => a.sort((p: any, q: any) => p - q)), () => each(numbers, (a: any) => a.sort((p: any, q: any) => q - p)), () => mixed().sort((p: any, q: any) => p - q).length, () => each(words, (a: any) => a.sort((p: any, q: any) => p < q ? -1 : p > q ? 1 : 0)), () => each(words, (a: any) => a.sort((p: any, q: any) => p.length - q.length)), () => each(holes, (a: any) => a.sort((p: any, q: any) => q - p)), () => each(list, (a: any) => a.sort((p: any, q: any) => p.key < q.key ? -1 : p.key > q.key ? 1 : q.id - p.id)), () => each(numbers, (a: any) => [a.toSorted((p: any, q: any) => p - q), a.toSorted((p: any, q: any) => q - p)]), () => each(holes, (a: any) => a.toSorted((p: any, q: any) => q - p)),
  () => each(numbers, (a: any) => a.sort(() => 0)), () => each(numbers, (a: any) => a.sort((p: any, q: any) => undefined)), () => each(words, (a: any) => a.sort((p: any, q: any) => (p < q ? "-1" : "1") as any)), () => each(list, (a: any) => a.sort((p: any, q: any) => p.key.x.y)), () => each(() => Object.freeze([2, 1]), (a: any) => a.sort((p: any, q: any) => p - q)), () => each(list, (a: any) => a.sort((p: any, q: any) => { p.n = 0; q.n = 0; return q.id - p.id; })),
  () => each(() => new Float64Array([3, 1, NaN, -0, 0, 2]), (a: any) => a.sort((p: any, q: any) => q - p)), () => each(() => new Uint8Array([3, 1, 250, 7]), (a: any) => [a.map((v: any) => v * 2), a.filter((v: any) => v > 2), a.reduce((p: any, v: any) => p + v), a.some((v: any) => v === 7)]),
  () => each(numbers, (a: any) => a.map(function (this: any, v: any) { return this.k * v; }, { k: 3 })), () => each(numbers, (a: any) => a.map((v: any) => v + 1, { k: 3 })), () => (["1", "2", "x"] as any).map(Number), () => ([0, 1, ""] as any).filter(Boolean), () => each(numbers, (a: any) => a.map(null)), () => each(numbers, (a: any) => a.sort("x")), () => "abc".split("").map((c: any) => c + c),
  () => Array.prototype.map.call({ length: 3, 0: 1, 2: 5 }, (v: any) => v * 2), () => Array.prototype.filter.call("abcab", (v: any) => v > "a"), () => each(list, (a: any) => a.flatMap((v: any) => [v.id, v.n])), () => each(list, (a: any) => a.flatMap((v: any) => v.id)),
  () => { const a = list().map((v: any) => ({ id: v.id, up: v })); let n: any = 0; for (let i = 0; i < 40; i++) { const b = new Array(3000).fill(0).map((v: any, k: any) => ({ k, v, a: [k] })); n += b[2999].a[0] + b.filter((x: any) => x.k > 2990).length; } return [a[3].up.key, n]; },
  () => { const nil: any = null, none: any = undefined, five: any = "5", low: any = "-1", word: any = "a"; return [nil < five, five < nil, nil > low, low >= nil, nil <= word, word > nil, none < word, nil >= "", nil < nil, five < low]; }, () => { const rows = [{ key: "b" }, { key: null }, { key: "-5" }, { key: "" }, {}] as any; return rows.map((p: any) => rows.filter((q: any) => p.key < q.key).length + rows.filter((q: any) => p.key >= q.key).length * 10); },
  () => { const deep = (n: any): any => n ? [n].map((v: any) => deep(v - 1) + 1)[0] : 0; return deep(50); }, () => { const nest = [[3, 1], [2], []]; return nest.map((r: any) => r.map((v: any) => v + 1).reduce((p: any, v: any) => p + v, 0)); },
  () => { const old = Array.prototype.map; const a = numbers(); (Array.prototype as any).map = function (this: any, f: any) { return "mine" + this.length; }; const r = a.map((v: any) => v); (Array.prototype as any).map = old; return [r, a.map((v: any) => -v)]; }, () => { (Array.prototype as any)[1] = "up"; const r = attempt(() => [holes().map((v: any) => v + "!"), holes().sort((p: any, q: any) => "" + p < "" + q ? -1 : 1)]); delete (Array.prototype as any)[1]; return r; },
];
for (let i = 0; i < cases.length; i++) { const run = cases[i]; console.log(i, attempt(run), attempt(run)); }
'''

VALUES = ['0', '1', '2', '3', '7', '-1', '-0', '2.5', 'NaN', '"a"', '"b"', '"10"', '""', 'null', 'undefined', 'true']


class Callbacks:
    """Random functions and the methods that call them."""
    # Names for the values that TypeScript refuses to calculate with.
    names = {'"a"': 'wordA', '"b"': 'wordB', '"10"': 'word10', '""': 'word0', 'null': 'nil', 'undefined': 'none', 'true': 'yes'}

    def __init__(self, seed):
        self.rng = random.Random(seed)

    def pick(self, *choices):
        return self.rng.choice(choices)

    def value(self, names, depth=0):
        name = self.pick(*names)
        if depth > 2 or self.rng.random() < .3:
            value = self.pick(*VALUES)
            return self.pick(name, name, self.names.get(value, value), f'{name}.n', f'{name}.t', 'near', 'far')
        x, y = self.value(names, depth + 1), self.value(names, depth + 1)
        return self.pick(f'({x} {self.pick("+", "-", "*", "/", "%", "&", "|")} {y})', f'({x} {self.pick("+", "-")} {y})',
                         f'({self.test(names, depth + 1)} ? {x} : {y})', f'-{x}'.replace('--', '- -'), f'[{x}, {y}].length', f'({{ n: {x}, t: {y} }}).t',
                         f'({name} || {y})', f'({name}.n && {y})')

    def test(self, names, depth=0):
        x, y = self.value(names, depth + 1), self.value(names, depth + 1)
        return self.pick(f'{x} {self.pick("<", "<=", ">", ">=")} {y}', f'{self.pick(names[0], names[0] + ".n", "far")} {self.pick("===", "!==")} {y}', f'!{names[0]}.n', f'({x} < {y} && {y} < {x})')

    def body(self, names):
        steps = []
        for _ in range(self.pick(0, 0, 1, 2)):
            name = self.pick(*names)
            steps.append(self.pick(f'near = {self.value(names)};', f'far = {self.value(names)};', f'if ({self.test(names)}) near = {name};',
                                   f'{name}.n = {self.value(names)};', f'if ({self.test(names)}) return {self.value(names)};',
                                   'if (left-- === 0) items.length = 5;', 'if (left-- === 0) items.push(3);'))
        return f'{{ {" ".join(steps)} return {self.pick(self.value, self.test)(names)}; }}'

    def order(self):
        """A comparison without contradictions: engines may answer those differently."""
        key = self.value(['@'])
        p, q = (key.replace('@', n) for n in 'pq')
        if self.pick(True, False):
            p, q = (f'(+({k}) || 0)' for k in (p, q))
            return self.pick(f'{{ return {p} - {q}; }}', f'{{ const x: any = {p}, y: any = {q}; return x < y ? 1 : x > y ? -1 : 0; }}')
        return f'{{ const x: any = "" + ({p}), y: any = "" + ({q}); return {self.pick("x < y ? -1 : x > y ? 1 : 0", "x === y ? 0 : x >= y ? -2 : 2.5")}; }}'

    def function(self, name):
        method = self.pick('map', 'map', 'filter', 'filter', 'sort', 'sort', 'toSorted', 'some', 'every', 'find', 'findIndex', 'findLast',
                           'forEach', 'reduce', 'reduceRight')
        names = {'sort': ['p', 'q'], 'toSorted': ['p', 'q'], 'reduce': ['p', 'q'], 'reduceRight': ['p', 'q']}.get(method, self.pick(['p'], ['p', 'k']))
        start = self.pick('', f', {self.pick(*VALUES)}') if method.startswith('reduce') else ''
        call = f'items.{method}(({", ".join(n + ": any" for n in names)}): any => {self.order() if "ort" in method else self.body(names)}{start})'
        return (f'function {name}(items: any): any {{ let far: any = {self.pick(*VALUES)}, left: any = {self.pick("3", "8", "99")}; near = 1; '
                f'const r = attempt(() => {call}); return [r, near, far, items]; }}\n'
                f'for (const make of kinds) console.log("{name}", attempt(() => {name}(make())));')

    def items(self, kind):
        size = self.pick(0, 3, 9, 17)
        make = {'numbers': lambda: self.pick('1', '2', '3.5', '-4', '100', '0', '-0', '7'), 'texts': lambda: self.pick('"a"', '"b"', '"ab"', '""', '"B"', '"zz"'),
                'records': lambda: f'{{ n: {self.pick("1", "2.5", "3", "-7")}, t: {self.pick(chr(34) + "x" + chr(34), chr(34) + "y" + chr(34))} }}',
                'mixed': lambda: self.pick(*VALUES, '', '{ n: 1 }', '{ n: "s", t: 2 }', '[4]')}[kind]
        return '() => [' + ', '.join(make() for _ in range(size)) + ']'

    def program(self, functions):
        return '\n'.join([SHOW + 'let near: any = 1;', 'const ' + ', '.join(f'{n}: any = {v}' for v, n in self.names.items()) + ';',
                          'const kinds: any[] = [' + ', '.join(self.items(k) for k in ('numbers', 'texts', 'records', 'mixed')) + '];',
                          *(self.function(f'f{i}') for i in range(functions))]) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seeds', type=int, default=3)
    parser.add_argument('--seed', type=int, help='run only this seed')
    parser.add_argument('--functions', type=int, default=14)
    args = parser.parse_args()
    if args.seed is None:
        check('callback-cases', SHOW + CASES)
    for seed in [args.seed] if args.seed is not None else range(1, args.seeds + 1):
        check(f'callbacks-{seed}', Callbacks(seed).program(args.functions))


if __name__ == '__main__':
    sys.exit(main())
