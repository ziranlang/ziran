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


def main():
    with tempfile.TemporaryDirectory() as name:
        folder = Path(name).resolve()
        for file, text in {**TYPED, **PLAIN}.items():
            (folder / file).write_text(text)
        expect(folder, 'main.ts', 'a 3 4 6 5 q 1 2 false false\n')
        expect(folder, 'main.js', 'a 6 7 Box,f,own\n')
        for file, missing in ('conflict.ts', 'same'), ('default.ts', 'default'):
            _, built = compile_file(folder / file)
            assert built.returncode and f'does not export {missing}' in built.stderr, (
                file, built.stderr)
    print('star exports PASS')


if __name__ == '__main__':
    main()
