#!/usr/bin/env python3
"""Class fields and defaults without a type get the one TypeScript infers.

The program prints the same as in Node, and wrong uses are still refused."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
WRONG = [
    ('s = new Set([1]);', 'this.s.add("x")'),
    ('m = new Map([["a", 1]]);', 'this.m.set("b", "c")'),
    ('m = new Map([["a", 1]]);', 'this.m.get("a").toFixed()'),
    ('p = [1, 2].map((x) => [x, "v"] as const);', 'this.p[0][2]'),
    ('p = ([["a", 1]] as [string, number][]).map(([k, v]) => k + v);', 'this.p[0].toFixed()'),
]
PROGRAM = '''
interface Item { id: number; tags: string[] }
const items: Item[] = [{ id: 1, tags: ["a", "b"] }, { id: 2, tags: [] }];
const wide = [1, "x"];
class Store {
  byId = new Map(items.map((item) => [item.id, item] as const));
  ids = new Set(items.map((item) => item.id));
  mixed = new Set(wide);
  chars = new Set("hello");
  copy = new Map(this.byId);
  both = [...items, ...items];
  nested = new Map([["a", new Set([1])], ["b", new Set([2, 3])]]);
  empty = new Map();
  none = new Set<string>();
  typed = new Map<string, number>([["q", 1]]);
  entries = [...this.byId.entries()];
  static all = new Set([true, false]);
  literal = new Set(["on", "off"] as const);
  private hidden = new Map([[1, { deep: "x" }]]);
  fresh = new Date(0);
  wait = Promise.resolve(3);
  run() {
    for (const [id, item] of this.byId) console.log(id + 1, item.tags.length);
    for (const id of this.ids) console.log(id * 2);
    for (const v of this.mixed) console.log(typeof v === "number" ? v + 1 : v.toUpperCase());
    for (const c of this.chars) console.log(c.toUpperCase());
    console.log(this.copy.get(1)!.id, this.both.length, this.both[3].tags.length);
    for (const [k, set] of this.nested) for (const n of set) console.log(k.toUpperCase(), n + 1);
    this.empty.set("k", { z: 1 }); console.log(this.empty.get("k").z);
    this.none.add("s"); for (const s of this.none) console.log(s.length);
    console.log(this.typed.get("q")! + 1, this.entries[0][1].id + 1);
    for (const b of Store.all) console.log(!b);
    for (const l of this.literal) console.log(l.length);
    console.log(this.hidden.get(1)!.deep.length, this.fresh.getTime() + 1);
    this.wait.then((n) => console.log(n + 1));
  }
}
new Store().run();
const holder = { set: new Set([1, 2]), map: new Map([["a", 1]]) };
function total(set = holder.set, map = new Map([["z", 26]])) { let all = 0; for (const n of set) all += n; for (const [, n] of map) all += n; return all; }
console.log(total(), total(new Set([5]), holder.map));
class Pairs {
  entries = Object.entries({ a: 1, b: 2 }).map(([key, value]) => key + value);
  indexed = items.map(({ id }, index) => [id, "v" + index] as const);
  map = new Map(items.map((item) => [item.id, "v" + item.id] as const));
  fixed = { list: [1, 2], name: "x" } as const;
  weak = new WeakMap([[items[0], 1]]);
}
const pairs = new Pairs();
for (const [id, name] of pairs.map) console.log(id + 1, name.length);
console.log(pairs.entries.join(), pairs.indexed[1][0] + 1, pairs.indexed[1][1].length);
console.log(pairs.fixed.list[1] + 1, pairs.fixed.name.length, pairs.weak.get(items[0])! + 1);
'''


def compile(source, output):
    return subprocess.run([str(ROOT / 'build/ziran-compile'), 'build', str(source), '-o', str(output)],
                          env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), text=True,
                          capture_output=True, timeout=120)


def main():
    with tempfile.TemporaryDirectory(prefix='field-types-') as temp:
        source, image = Path(temp) / 'app.ts', Path(temp) / 'app.zx'
        source.write_text(PROGRAM)
        built = compile(source, image)
        assert built.returncode == 0, built.stderr
        expected = subprocess.check_output(['node', '--experimental-transform-types',
                                            '--no-warnings', source], text=True, timeout=60)
        actual = subprocess.check_output([ROOT / 'build/ziran-run', image], text=True, timeout=60)
        assert actual == expected, actual
        for field, use in WRONG:
            source.write_text(f'class A {{ {field} f() {{ {use}; }} }}\nnew A().f();\n')
            assert compile(source, image).returncode != 0, 'accepted: ' + use
    print('PASS fields and defaults without a type')


if __name__ == '__main__':
    main()
