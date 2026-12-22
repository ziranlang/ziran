#!/usr/bin/env python3
"""Check Boolean, Symbol and BigInt methods from the language module, natively and on the web."""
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
    expected = (ROOT / 'tests/zx-image/primitive_methods.txt').read_text()
    image, bundle = ROOT / 'build/primitive-methods.zx', ROOT / 'build/primitive-methods.mjs'
    run('build/ziran-compile', 'build', 'tests/zx-image/primitive_methods.ts', '-o', str(image))
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm', '--target=es2022',
        '--loader:.wasm=binary', '--outfile=' + str(bundle), input=DRIVER.replace('IMAGE', repr(str(image))))
    for name, text in (('native', run('build/ziran-run', str(image))), ('web', run('node', str(bundle)))):
        if text != expected:
            lines = [f'{a!r} != {b!r}' for a, b in zip(expected.splitlines(), text.splitlines()) if a != b]
            raise AssertionError((name, lines[:5] or text[-300:]))
        print(f'PASS Boolean, Symbol and BigInt methods, {name}')


if __name__ == '__main__':
    main()
