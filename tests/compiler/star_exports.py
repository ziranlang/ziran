#!/usr/bin/env python3
"""`export * from` in TypeScript and JavaScript: values, types, conflicts and own names."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}

TYPED = {
    'c.ts': '''export const same = 1;
export const own = "c";
export class Box {
  constructor(public v: number) {}
  get(): number { return this.v; }
}
export interface Shape { side: number }
export type Id = string | number;
export default 9;
''',
    # An enum beside an import, in a file that is read for its types, stopped the compiler.
    'd.ts': '''export const same = 2;
export const [x, { y }] = [3, { y: 4 }] as const;
export { Box } from "./c.ts";
export enum Color { Red, Blue }
''',
    'a.ts': 'export * from "./c.ts";\nexport * from "./d.ts";\nexport const own = "a";\n',
    'top.ts': 'export * from "./a.ts";\nexport * as inner from "./d.ts";\n',
    'named.ts': 'export { Box } from "./c.ts";\n',
    'main.ts': '''import { own, x, y, Box, Color, inner } from "./top.ts";
import type { Shape, Id } from "./top.ts";
import * as all from "./top.ts";
import type { Box as Named } from "./named.ts";
const shape: Shape = { side: 5 };
const id: Id = "q";
const box: Named = new Box(6);
console.log(own, x, y, box.get(), shape.side, id, Color.Blue, inner.same,
  "same" in all, "default" in all);
''',
    'conflict.ts': 'import { same } from "./top.ts";\nconsole.log(same);\n',
    'default.ts': 'import nine from "./top.ts";\nconsole.log(nine);\n',
}
PLAIN = {
    'c.js': 'export const same = 1, own = "c";\nexport class Box { get() { return 6; } }\n'
            'export default 9;\n',
    'd.js': 'export const same = 2;\nexport { Box } from "./c.js";\n'
            'export function f({ z }) { return z; }\n',
    'top.js': 'export * from "./c.js";\nexport * from "./d.js";\nexport let own = "a";\n',
    'main.js': '''import { own, Box, f } from "./top.js";
import * as all from "./top.js";
console.log(own, new Box().get(), f({ z: 7 }), Object.keys(all).sort().join());
''',
}


def compile_file(source):
    image = source.with_suffix('.zx')
    return image, subprocess.run([str(ROOT / 'build/ziran-compile'), 'build', str(source), '-o',
                                  str(image)], env=ENV, text=True, capture_output=True)


def expect(folder, name, output):
    image, built = compile_file(folder / name)
    assert built.returncode == 0, (name, built.stderr)
    ran = subprocess.run([str(ROOT / 'build/ziran-run'), str(image)], env=ENV, text=True,
                         capture_output=True)
    assert ran.stdout == output, (name, ran.stdout, ran.stderr)


def check_resolution(folder):
    sources = {
        'record.json': '{"count": 42}',
        'record.ts': 'import {count} from "./record.json"; console.log(count);',
        'record.js': 'import data from "./record.json" with {"type":"json",}; console.log(data.count);',
        'empty.js': 'import "./c.js" with {}; export * from "./d.js" with {};',
        'attrs.js': 'import * as ns from "./empty.js"\nwith\n{}; console.log(ns.same);',
        'loop.js': 'export {b as a} from "./other.js";',
        'other.js': 'export {a as b} from "./loop.js";',
        'origin.js': 'export const real=3; export {value} from "./via.js";',
        'via.js': 'export {real as value} from "./origin.js";',
        'fault.js': 'import {missing} from "./c.js";',
    }
    for name, text in sources.items():
        (folder / name).write_text(text + '\n')
    for name, output in [('record.js', '42\n'), ('record.ts', '42\n'), ('attrs.js', '2\n')]:
        expect(folder, name, output)
    # A repeated module is allowed when the requested name reaches a declaration.
    _, built = compile_file(folder / 'origin.js')
    assert built.returncode == 0, built.stderr
    for text, diagnostic in [
            ('export {a} from "./loop.js";', 'module does not export'),
            ('import {count} from "./record.json" with {type:"json"};', 'module does not export count'),
            ('export {count as n} from "./record.json" with {type:"json"};', 'module does not export count'),
            ('import "./fault.js"; import "./c.js" with {if:"", "other":"x",};', 'module does not export missing'),
            ('import "./c.js" with {if:""};', 'unsupported import attribute'),
            ('import "./c.js" with {type:"nope"};', 'unsupported import type'),
            ('import "./c.js" with {foo:"", "foo":""};', 'TS1117'),
            ('export * from "./c.js" with {foo:"", f\\u006fo:""};', 'TS1117'),
            ('import x from "./c.js" with {type:1};', 'TS1003'),
            ('import "./c.js" with {1:"x"};', 'TS1003')]:
        source = folder / 'bad.js'
        source.write_text(text + '\n')
        _, built = compile_file(source)
        assert built.returncode == 1 and diagnostic in built.stderr, (text, built.stderr)


def main():
    with tempfile.TemporaryDirectory() as name:
        folder = Path(name).resolve()
        for file, text in {**TYPED, **PLAIN}.items():
            (folder / file).write_text(text)
        check_resolution(folder)
        expect(folder, 'main.ts', 'a 3 4 6 5 q 1 2 false false\n')
        expect(folder, 'main.js', 'a 6 7 Box,f,own\n')
        for file, missing in ('conflict.ts', 'same'), ('default.ts', 'default'):
            _, built = compile_file(folder / file)
            assert built.returncode and f'does not export {missing}' in built.stderr, (
                file, built.stderr)
    print('star exports PASS')


if __name__ == '__main__':
    main()
