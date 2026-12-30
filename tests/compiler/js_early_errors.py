#!/usr/bin/env python3
"""JavaScript that is no valid program is refused, and its valid neighbours are not."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}

INVALID = {
    ' #!misplaced': 'TS1127',
    '#!first\n#!second': 'TS1127',
    '/* comment */#!misplaced': 'TS1127',
    'let n=1; n --> invalid tokens': '',
    'let async; for (async of [1]) {}': 'TS1106',
    'const o = { if };': '',
    'export async function f() { const await = 1; }': '',
    'function* g() { const yield_ = 1; var yield = 2; }': '',
    'async function f(x = await 1) {}': '',
    'class A { x = arguments; }': 'TS2815',
    'class A { static { arguments; } }': 'TS2815',
    'class A { static { (await) => 1; } }': '',
    'class A { static prototype() {} }': 'TS2699',
    'class A { #x; f() { delete this.#x; } }': 'TS18011',
    'class A { #x; f(o) { const { #x: y } = o; } }': 'TS18016',
    'class A { #x; f(o) { const { #x } = o; } }': '',
    'const x = 3in [];': 'TS1351',
    'const x = 1_000n5;': '',
    '"use strict"; const s = "\\8";': 'TS1488',
    '"use strict"; const s = "\\01";': 'TS1488',
    'v\\u0061r x = 1;': 'TS1260',
    'export d\\u0065fault 0;': 'TS1260',
    'export {} \\u0066rom "./other.js";': 'TS1260',
    'const f = new import("./other.js");': '',
    'function f() { new.target = 1; }': 'TS1181',
    'let rest; ({ ...rest, } = {});': 'TS1013',
    'let rest; for ([...rest,] of []) ;': 'TS1013',
    'switch (1) { case 1: using x = null; }': 'TS1547',
    'function f(o) { return o.#x; }': 'TS18016',
    'class A { constructor() {} constructor() {} }': 'TS2392',
    'class A { get constructor() { return 1; } }': 'TS1341',
    'class A { async constructor() {} }': 'TS1089',
    'class A { static constructor; }': 'TS18006',
    'class A { #x() {} #x() {} }': 'TS2300',
    'class A { m() { super(); } }': 'TS2337',
    'class A { static { return; } }': 'TS18041',
    'async function f() { class A { static { await 0; } } }': 'TS1359',
    'class A extends () => {} {}': 'TS1109',
    'if (1) class A {}': 'TS1156',
    'label: class A {}': 'TS1344',
    'try { 1; }': 'TS1472',
    'const o = { __proto__: null, "__proto__": null };': 'TS1117',
    'const o = { 0 };': 'TS1005',
    'const f = ()\n=> 1;': 'TS1200',
    'const f = ...x => x;': 'TS1109',
    'const s = `\\01`;': 'TS1488',
    'let o = {}; o."x";': 'TS1003',
    '"use strict"; let x; delete x;': 'TS1102',
    'this++;': 'TS1181',
    '({}) = 1;': 'TS1181',
    '[arguments] = [1];': 'TS1100',
    'for (import.meta in {}) ;': 'TS1181',
    'for (var x o\\u0066 []) ;': 'TS1260',
    'for (true ? 0 : 0 in {}; false;) ;': '',
    'var \\u00a0x;': 'TS1127',
    'var \u2e2f;': 'TS1127',
    'function* g(a) { let a; }': 'TS2451',
    'function* g() { (x = yield) => {}; }': 'TS2523',
    'class A {} export default async function A() {}': 'TS2300',
    'export var a, a;': 'TS2300',
    'import { x as eval } from "./other.js";': 'TS1215',
    'export { nothing };': 'TS2661',
    'class A { #x; f() { return #x in #x in this; } }': 'TS1451',
}
VALID = '''const o = { if: 1, async: 2, \\u0061b: 3 };
const { if: when, async } = o;
function escapedTarget() {
  let async;
  for (\\u0061sync of [40]) {}
  for (as\\u0079nc of [async + 2]) {}
  return async;
}
console.log(escapedTarget());
const caf\\u00e9 = 1, \u00aa = 2;
console.log(caf\u00e9 + \u00aa, `\\0`.length, delete o.missing, 1 ? 2 : "if" in o);
class Derived extends class {} {
  constructor() { const make = () => super(); make(); this.y = 6; }
}
console.log(new Derived().y);
class Late { field = async () => await 7; }
new Late().field().then((value) => console.log(value));
let rest, first;
[first, ...rest] = [1, 2, 3];
({ if: first, ...rest } = o);
class A {
  #x = 5;
  static async() { return "static"; }
  arguments() { return [this.#x, "\\0", 0x1f, 1e3, .5].length; }
}
class B {
  static { new (class { constructor(x = typeof await) { this.x = x; } }); (function* (x = 1) { const y = x; }); ({ set of(await) {} }); }
}
function f() { return new.target === undefined && arguments.length; }
async function g() { const yields = await 1; return yields; }
console.log(when, async, o.ab, first, Object.keys(rest).join(), A.async(), new A().arguments(), f(1));
g().then(value => console.log(value));
'''


def build(folder, name, text, suffix='.js'):
    source = folder / f'{name}{suffix}'
    source.write_text(text)
    return subprocess.run([str(ROOT / 'build/ziran-compile'), 'build', str(source), '-o',
                           str(source.with_suffix('.zx'))], env=ENV, text=True, capture_output=True)


def main():
    with tempfile.TemporaryDirectory() as name:
        folder = Path(name).resolve()
        (folder / 'other.js').write_text('export default 1;\n')

        def refused(item):
            number, (text, code) = item
            built = build(folder, f'bad{number}', text + '\n')
            return None if built.returncode == 1 and code in built.stderr else (
                text, code, built.returncode, built.stderr)

        with ThreadPoolExecutor(4) as pool:
            wrong = [w for w in pool.map(refused, enumerate(INVALID.items())) if w]
        assert not wrong, '\n'.join(map(str, wrong))
        for prefix in ('<!-- ignored', '--> ignored', 'function f(x = await 1) {}'):
            built = build(folder, 'module-comment', prefix + '\nexport {};', '.mjs')
            assert built.returncode == 1 and 'TS1' in built.stderr, built.stderr
        for ending in ('\n', '\r', '\u2028', '\u2029'):
            built = build(folder, 'hashbang', '#! ignored' + ending + 'console.log(42);', '.mjs')
            assert built.returncode == 0, built.stderr
            ran = subprocess.run([str(ROOT / 'build/ziran-run'), str(folder / 'hashbang.zx')],
                                 env=ENV, text=True, capture_output=True)
            assert ran.returncode == 0 and ran.stdout == '42\n', (ran.stdout, ran.stderr)
        comments = ('/* first */ --> ignored\n<!-- ignored\nlet x = 2;\n'
                    'if (!(x-->1) || x !== 1) throw new Error("decrement");\n'
                    '/* new\nline */ --> ignored\n')
        built = build(folder, 'good', comments + VALID)
        assert built.returncode == 0, built.stderr
        ran = subprocess.run([str(ROOT / 'build/ziran-run'), str(folder / 'good.zx')], env=ENV,
                             text=True, capture_output=True)
        assert ran.stdout == ('42\n3 1 true 2\n6\n1 2 3 1 async,ab static 5 1\n'
                              '7\n1\n'), (ran.stdout, ran.stderr)
    print(f'JavaScript early errors PASS: {len(INVALID)} programs refused')


if __name__ == '__main__':
    main()
