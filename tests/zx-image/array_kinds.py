#!/usr/bin/env python3
"""Elements of arrays hold what the program puts in them.

Each case puts a value of another kind into the array wherever it can escape,
be written through a key, a pattern, a loop or its length, reach a callback, or
come back from a method, so an element taken as a number would print a wrong
result. The JavaScript and TypeScript files are the same programs, the
TypeScript one with `any` declarations; array_kinds.txt is Node's output."""
import json

from js_json_adapter import ROOT, run

DRIVER = '''
import fs from "node:fs";
import { decode } from "./src/zx/format.ts";
import { installReader } from "./src/zx/reader.ts";
import reader from "./build/zx-reader.wasm";
import { Runtime } from "./src/platform/web/runtime.ts";
installReader(reader);
const program = decode(fs.readFileSync(IMAGE));
const write = (text, kind) => process.stdout.write(kind === "line" ? text + "\\n" : text);
await new Runtime(program, { write }).start();
'''


def check(extension):
    expected = (ROOT / 'tests/zx-image/array_kinds.txt').read_text()
    cases = (ROOT / f'tests/zx-image/array_kinds.{extension}').read_text().split('\n// ---\n')
    native, web = [], []
    for index, case in enumerate(cases):
        source = ROOT / f'build/array-kinds-{index}.{extension}'
        image, bundle = source.with_suffix('.zx'), source.with_suffix('.mjs')
        source.write_text(case)
        run('build/ziran-compile', 'build', str(source), '-o', str(image))
        run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
            '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(bundle),
            input=DRIVER.replace('IMAGE', repr(str(image))))
        if index == 0:
            # All numbers: neither operator rules nor the console module.
            details = json.loads(run('build/ziran-compile', 'inspect', str(image), '--details'))
            linked = [m['id'] for m in details['modules'] if m['id'] != source.stem]
            assert not linked, (extension, linked)
        native.append(run('build/ziran-run', str(image)))
        web.append(run('node', str(bundle)))
    joined = lambda outputs: ''.join(text.rstrip('\n') + '\n' for text in outputs)
    for name, text in (('native', joined(native)), ('web', joined(web))):
        if text != expected:
            lines = [f'case {i}: {b!r} != {a!r}' for i, (a, b) in
                     enumerate(zip(expected.splitlines(), text.splitlines())) if a != b]
            raise AssertionError((extension, name, lines[:5] or text[-300:]))
        print(f'PASS array kinds of .{extension}, {name}')


def main():
    check('js')
    check('ts')


if __name__ == '__main__':
    main()
