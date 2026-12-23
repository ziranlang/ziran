#!/usr/bin/env python3
"""The static methods of Object, called, read as values and replaced, as in Node.

The runner has no table of them: the compiler calls them directly, and a
program that reads one as a value, reads the Object function itself or replaces
one links ziran/javascript/object-statics, which defines them with their names
and lengths. object_statics.txt is Node's output."""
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

# Cases that only call the methods, so they link no definitions.
DIRECT = {0, 9, 11}


def main():
    expected = (ROOT / 'tests/zx-image/object_statics.txt').read_text()
    cases = (ROOT / 'tests/zx-image/object_statics.js').read_text().split('\n// ---\n')
    native, web = [], []
    for index, case in enumerate(cases):
        source = ROOT / f'build/object-statics-{index}.js'
        image, bundle = source.with_suffix('.zx'), source.with_suffix('.mjs')
        source.write_text(case)
        run('build/ziran-compile', 'build', str(source), '-o', str(image))
        run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
            '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(bundle),
            input=DRIVER.replace('IMAGE', repr(str(image))))
        details = json.loads(run('build/ziran-compile', 'inspect', str(image), '--details'))
        linked = any(m['id'].endswith('/object-statics.c') for m in details['modules'])
        if linked == (index in DIRECT):
            raise AssertionError((index, 'links' if linked else 'lacks', 'object-statics.c'))
        native.append(run('build/ziran-run', str(image)))
        web.append(run('node', str(bundle)))
    joined = lambda outputs: ''.join(text.rstrip('\n') + '\n' for text in outputs)
    for name, text in (('native', joined(native)), ('web', joined(web))):
        if text != expected:
            lines = [f'{b!r} != {a!r}' for a, b in zip(expected.splitlines(), text.splitlines())
                     if a != b]
            raise AssertionError((name, lines[:5] or text[-300:]))
        print(f'PASS Object static methods, {name}')


if __name__ == '__main__':
    main()
