#!/usr/bin/env python3
"""Functions and classes without a name of their own take the one of what holds them.

The same program with and without types prints the names that Node gives."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
DEFAULTS = ['() => 1', 'function () { return 1; }', 'class { x = 1; }', 'function named() { return 1; }',
            '(function () { return 1; })', 'async () => 1', 'class {}', 'function* () { yield 1; }']
MAIN = '''
const x = () => 1, K = class {}, L = class { x = 1; m() {} };
let y = function () {}, v: any, w: any, M: any;
v = () => 1; w ??= () => 1; M = class { x = 1; };
const { z = () => 2, N = class {} } = {} as any, [first = () => 1] = [] as any[];
const o: any = { p: () => 1, r: class {}, s: class { m() {} }, m() {}, own: function other() {} };
class S { t = () => 1; f = class {}; static u = function () {}; }
function initial(q = () => 1) { return q.name; }
const held: any = {}; held.none = () => 1;
print(x, K, L, y, v, w, M, z, N, first, o.p, o.r, o.s, o.m, o.own, new S().t, new S().f, S.u, S, held.none, x.bind(null));
print({ name: initial() }, () => 1, class {}, function () {});
let asked = 0;
const key = (text: any) => { asked++; return text; }, tag = Symbol("tag"), bare = Symbol(), literal = "lit";
const c: any = { [key("a")]: () => 1, [key("b")]() {}, [key(tag)]: function () {}, [key(bare)]: () => 1,
  [key(6)]: () => 1,
  [key("c")]: class {}, [key("s")]: class { static name = "own"; }, [key("o")]: function other() {},
  *[key("g")]() {}, async [key("w")]() {}, [Symbol.iterator]() {}, ["x"]: () => 1, [literal]() {} };
print(c.a, c.b, c[tag], c[bare], c[6], c.c, c.s, c.o, c.g, c.w, c[Symbol.iterator], c.x, c.lit);
const d: any = { get [key("p")]() { return 1; }, set [key("p")](v: any) {}, get q() { return 1; }, [key("r")]: () => 1,
  v: () => 1, w: class {} };
const get = (from: any, at: any) => Object.getOwnPropertyDescriptor(from, at)!;
print(get(d, "p").get, get(d, "p").set, get(d, "q").get, d.r, d.v, d.w);
class T { m() {} static n() {} [literal]() {} static [literal] = () => 1;
  [Symbol.iterator]() { return [][Symbol.iterator](); } static get g() { return 1; } static set g(v: any) {}
  #p = () => 1; #q() {} hidden(): any[] { return [this.#p, this.#q]; }
  static async *[tag]() {} }
const t: any = new T();
print(t.m, T.n, t.lit, (T as any).lit, t[Symbol.iterator], get(T, "g").get, get(T, "g").set, ...t.hidden());
print((T as any)[tag]);
class Own { static name = "mine"; static length = 7; }
class Called { static name() { return "called"; } }
print(Own, { name: Own.length }, { name: (Called as any).name() }, { name: Object.keys(Own).join() });
print({ name: asked });
'''


def run(*args, **options):
    return subprocess.run([str(a) for a in args], check=True, text=True, timeout=120,
                          stdout=subprocess.PIPE, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), **options).stdout


def main():
    names = [f'd{i}' for i in range(len(DEFAULTS))]
    with tempfile.TemporaryDirectory(prefix='function-names-') as temp:
        work = Path(temp)
        for name, value in zip(names, DEFAULTS):
            for extension in ('ts', 'mjs'):
                (work / f'{name}.{extension}').write_text(f'export default {value};\n')
        typed = ('const print = (...all: any[]) => console.log(all.map((one) => one.name).join("|"));\n'
                 + MAIN + f'print({", ".join(names)});\n')
        plain = run('node', '--no-warnings', '-e', 'process.stdout.write(require("node:module")'
                    '.stripTypeScriptTypes(require("node:fs").readFileSync(0, "utf8")))', input=typed)
        for extension, source in (('mjs', plain), ('ts', typed)):
            imports = ''.join(f'import {name} from "./{name}.{extension}";\n' for name in names)
            (work / f'main.{extension}').write_text(imports + source)
            expected = run('node', work / 'main.mjs')
            run(ROOT / 'build/ziran-compile', 'build', work / f'main.{extension}', '-o', work / 'app.zx')
            actual = run(ROOT / 'build/ziran-run', work / 'app.zx')
            assert actual == expected, (extension, expected, actual)
    print('PASS names of functions and classes')


if __name__ == '__main__':
    main()
