#!/usr/bin/env python3
"""Check the boxed test on native ZX and in the web runtime."""
import subprocess

from js_json_adapter import ROOT, run

DRIVER = '''
import fs from "node:fs";
import { decode } from "./src/zx/format.ts";
import { installReader } from "./src/zx/reader.ts";
import reader from "./build/zx-reader.wasm";
import { Runtime } from "./src/platform/web/runtime.ts";
installReader(reader);
const program = decode(fs.readFileSync(IMAGE));
await new Runtime(program, { write: (text) => console.log(text) }).start();
'''


def main():
    image, bundle = ROOT / 'build/boxed.zx', ROOT / 'build/boxed.mjs'
    run('build/ziran-compile', 'build', 'tests/zx-image/boxed.ts', '-o', str(image))
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm', '--target=es2022',
        '--loader:.wasm=binary', '--outfile=' + str(bundle), input=DRIVER.replace('IMAGE', repr(str(image))))
    for name, text in (('native', run('build/zx-core', str(image))), ('web', run('node', str(bundle)))):
        if text != 'PASS boxed values\n':
            raise AssertionError((name, text))
        print(f'PASS boxed values, {name}')
    # A kind the format doesn't know is an error, never a quiet no.
    bad = ROOT / 'build/boxed-kind.zx'
    run('build/ziran-compile', 'build', 'tests/zx-image/boxed_kind.ts', '-o', str(bad))
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm', '--target=es2022',
        '--loader:.wasm=binary', '--outfile=' + str(bundle), input=DRIVER.replace('IMAGE', repr(str(bad))))
    for name, command in (('native', ('build/zx-core', str(bad))), ('web', ('node', str(bundle)))):
        result = subprocess.run(command, cwd=ROOT, text=True, capture_output=True)
        if not result.returncode or 'the kind of a plain value' not in result.stderr:
            raise AssertionError((name, result.returncode, result.stdout, result.stderr))
        print(f'PASS unknown kind refused, {name}')


if __name__ == '__main__':
    main()
