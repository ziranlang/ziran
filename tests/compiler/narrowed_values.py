#!/usr/bin/env python3
"""Values that change after a test or an assignment gave them a narrower type.

As in tsc, `x = null; load(); x === null` is checked with the type that the assignment
gives, although load can change x. The program must still compute what Node computes, so
the compiler may use such a type only where nothing in between can have changed the value.
Every line of narrowed_values.txt is the body of a function; its result is compared with
Node's. A line that starts with `=` has nothing that changes x, and must not bring the
general operators. With --random, functions made at random are compared as well.

    python3 tests/compiler/narrowed_values.py [--random SEED COUNT]
"""
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import narrowed_random

START = '''const c: boolean = Date.now() > 0;
function run(f: () => void) { f(); }
'''
NODE = ['node', '--experimental-transform-types', '--no-warnings']


def output(*command):
    return subprocess.run([str(part) for part in command], capture_output=True, text=True, timeout=300)


def build(source, image):
    return output(ROOT / 'build/ziran-compile', 'build', source, '-o', image)


def compare(folder, number, body):
    """What is wrong with one line, or None."""
    quiet = body.startswith('=')
    body = body.lstrip('= ')
    wait = 'await ' in body
    source, image = folder / f'line{number}.ts', folder / f'line{number}.zx'
    source.write_text(('' if quiet else START)
                      + f'{"async " if wait else ""}function test() {{ {body} }}\n'
                      + (f'console.log(await test());\nexport {{}};\n' if wait else 'console.log(test());\n'))
    built = build(source, image)
    if built.returncode:
        return f'refused: {built.stderr[:300]}'
    if quiet and b'javascript/operands.c' in image.read_bytes():
        return 'x lost its type'
    node, ours = output(*NODE, source), output(ROOT / 'build/ziran-run', image)
    return None if node.stdout and ours.stdout == node.stdout else f'gives {ours.stdout}{ours.stderr[:200]} instead of {node.stdout}{node.stderr[:200]}'


OTHER_FILES = {
    'store.ts': '''export let current: number | string = 1;
export function rename(): void { current = "s"; }
''',
    'host.c': '''#include <zx.h>
static Value calls(Value callback) { return zx_call(callback); }
static Value reads(Value text) { return zxv_length(text); }
static void zx_module_init(void) {
  zxv_export("calls", zxv_callback(calls));
  zxv_export("reads", zxv_callback(reads));
}
''',
    'host.c.d.ts': '''export declare function calls(callback: () => void): void;
export declare function reads(text: string): number;
''',
    'main.ts': '''import { current, rename } from "./store.ts";
import { calls, reads } from "./host.c";
if (typeof current === "number") { rename(); console.log(current + 1, typeof current); }
let x: number | string = 1;
x = 1; calls(() => { x = "s"; }); console.log(x + 1);
x = 1; reads("abc"); console.log(x + 1);
'''}


def other_files(folder):
    """Variables that another module changes, or a C function that calls back."""
    for name, text in OTHER_FILES.items():
        (folder / name).write_text(text)
    image = folder / 'main.zx'
    built = build(folder / 'main.ts', image)
    result = output(ROOT / 'build/ziran-run', image) if not built.returncode else built
    return None if result.stdout == 's1 string\ns1\n2\n' else f'other files: {result.stdout}{result.stderr[:300]}'


def main():
    lines = [line for line in Path(__file__).with_suffix('.txt').read_text().splitlines() if line and line[0] != '#']
    random = sys.argv[2:4] if '--random' in sys.argv[1:2] else ['1', '120']
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as folder:
        folder = Path(folder)
        with ThreadPoolExecutor(4) as pool:
            found = list(pool.map(lambda item: compare(folder, *item), enumerate(lines)))
        wrong = [f'{line}\n  {error}' for line, error in zip(lines, found) if error]
        wrong += filter(None, [other_files(folder)])
        ran, errors = narrowed_random.compare(ROOT, folder, int(random[0]), int(random[1]))
        wrong += errors
    if wrong:
        sys.exit('FAIL narrowed_values:\n' + '\n'.join(wrong))
    print(f'narrowed_values: {len(lines)} functions and {ran} made at random give what Node gives')


if __name__ == '__main__':
    main()
