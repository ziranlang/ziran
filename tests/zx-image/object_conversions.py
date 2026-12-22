#!/usr/bin/env python3
"""Check conversions without method names from the language module, natively and on the web."""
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
    """Every case is its own program, so a site that fails to keep the
    installer cannot hide behind another case that keeps it."""
    expected = (ROOT / 'tests/zx-image/object_conversions.txt').read_text()
    cases = (ROOT / 'tests/zx-image/object_conversions.ts').read_text().split('\n// ---\n')
    native, web = [], []
    for index, case in enumerate(cases):
        source = ROOT / f'build/object-conversions-{index}.ts'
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
            lines = [f'{a!r} != {b!r}' for a, b in zip(expected.splitlines(), text.splitlines()) if a != b]
            raise AssertionError((name, lines[:5] or text[-300:]))
        print(f'PASS conversions without method names, {name}')


if __name__ == '__main__':
    main()
