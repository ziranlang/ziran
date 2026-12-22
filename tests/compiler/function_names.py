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
