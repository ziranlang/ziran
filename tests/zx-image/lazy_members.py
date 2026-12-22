#!/usr/bin/env python3
"""A function's lazy prototype member, as in Node.

Which functions have one, own-key order, descriptors, `in`, assignment,
definition and deletion before the first read, freezing, generators, `new` and
`instanceof`, natively and on the web. Function records name the member's
initializer from ziran/javascript/function-prototype once the compiler switches
over (spec: execution.md, Lazy members). lazy_members.txt is Node's output."""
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


def main():
    expected = (ROOT / 'tests/zx-image/lazy_members.txt').read_text()
    cases = (ROOT / 'tests/zx-image/lazy_members.js').read_text().split('\n// ---\n')
    native, web = [], []
    for index, case in enumerate(cases):
        source = ROOT / f'build/lazy-members-{index}.js'
        image, bundle = source.with_suffix('.zx'), source.with_suffix('.mjs')
        source.write_text(case)
        run('build/ziran-compile', 'build', str(source), '-o', str(image))
        run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
            '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(bundle),
            input=DRIVER.replace('IMAGE', repr(str(image))))
        native.append(run('build/ziran-run', str(image)))
        web.append(run('node', str(bundle)))
    joined = lambda outputs: ''.join(text.rstrip('\n') + '\n' for text in outputs)
    for name, text in (('native', joined(native)), ('web', joined(web))):
        if text != expected:
            lines = [f'{b!r} != {a!r}' for a, b in zip(expected.splitlines(), text.splitlines())
                     if a != b]
            raise AssertionError((name, lines[:8] or text[-300:]))
        print(f'PASS lazy prototype members, {name}')


if __name__ == '__main__':
    main()
