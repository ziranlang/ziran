#!/usr/bin/env python3
"""Methods that all objects of a class from C share, and the numbers its fields hold.

The same image runs interpreted, as a native package and in the browser runner, and all
must print shared_methods/expected.txt. live_code.py runs it in the Wasm engine."""
import shutil
import tempfile
from pathlib import Path

from js_json_adapter import ROOT, compare, run

DRIVER = '''
import fs from "node:fs";
import { decode } from "./src/zx/format.ts";
import { installReader } from "./src/zx/reader.ts";
import reader from "./build/zx-reader.wasm";
import { Runtime } from "./src/platform/web/runtime.ts";
installReader(reader);
const program = decode(fs.readFileSync(process.argv[2]));
const write = (text, kind) => process.stdout.write(kind === "line" ? text + "\\n" : text);
await new Runtime(program, { write }).start();
'''


def main():
    folder = ROOT / 'tests/zx-image/shared_methods'
    expected = (folder / 'expected.txt').read_text()
    work = Path(tempfile.mkdtemp(prefix='shared-methods-', dir=ROOT / 'build'))
    try:
        image, bundle = work / 'main.zx', work / 'main.mjs'
        run('build/ziran-compile', 'build', str(folder / 'main.ts'), '-o', str(image))
        compare('interpreted', run('build/ziran-run', str(image)), expected)
        run('./ziran', 'package', str(image), '-o', str(work / 'native'), '--no-gpu')
        compare('native', run(str(work / 'native/ziran-run'), '--config',
                              str(work / 'native/launch.json')), expected)
        run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
            '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(bundle), input=DRIVER)
        compare('web', run('node', str(bundle), str(image)), expected)
    finally:
        shutil.rmtree(work)
    print('PASS shared methods and number fields, interpreted, native and in the browser runner')


if __name__ == '__main__':
    main()
