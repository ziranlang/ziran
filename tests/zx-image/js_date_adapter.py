#!/usr/bin/env python3
"""Compare Date preparation's portable C99 bodies with Node in explicit UTC."""
from pathlib import Path
import os
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def run(*args, **kwargs):
    result = subprocess.run(args, cwd=ROOT, text=True, capture_output=True,
                            env={**os.environ, 'TZ': 'UTC'}, **kwargs)
    if result.returncode:
        error = '\n'.join(line[:400] for line in result.stderr.splitlines())
        raise RuntimeError(f'{args}: {error}')
    return result.stdout


def compare(name, actual, expected):
    if actual != expected:
        a, e = actual.splitlines(), expected.splitlines()
        differences = [(i + 1, x, y) for i, (x, y) in enumerate(zip(a, e)) if x != y]
        raise AssertionError((name, len(a), len(e), differences[:8]))


def main():
    fixture = ROOT / 'tests/zx-image/js_date_adapter.mjs'
    image = ROOT / 'build/js-date-adapter.zx'
    bundle = ROOT / 'build/js-date-adapter-driver.mjs'
    source = fixture.read_text()
    start = source.index('export function main()')
    reference = '''const print=console.log;
const clipDateTime=time=>Number.isFinite(time)&&Math.abs(time)<=8640000000000000?Math.trunc(time)+0:NaN;
const makeUTCDate=Date.UTC;
const utc=Date.UTC;
const parseISODateUTC=Date.parse;
const formatISODate=time=>new Date(time).toISOString();
'''+source[start:]+'\nmain();'
    expected = run('node', '--input-type=module', '--eval', reference)
    run('build/ziran-compile', 'build', str(fixture), '-o', str(image))
    compare('native Date differential', run('build/zx-core', str(image)), expected)
    driver = f'''
import fs from "node:fs";
import {{decode}} from "./src/zx/format.ts";
import {{installReader}} from "./src/zx/reader.ts";
import reader from "./build/zx-reader.wasm";
import {{Runtime}} from "./src/platform/web/runtime.ts";
installReader(reader);
const output=[];
const runtime=new Runtime(decode(fs.readFileSync({str(image)!r})),
  {{write(text){{output.push(text + "\\n")}}}});
await runtime.start();
process.stdout.write(output.join(""));
'''
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
        '--target=es2022', '--loader:.wasm=binary', '--sourcefile=js-date-adapter-driver.ts',
        '--outfile=' + str(bundle), input=driver)
    compare('web Date differential', run('node', str(bundle)), expected)
    print(f'Date preparation: {len(expected.splitlines())} matching output lines, Node/native/web')


if __name__ == '__main__':
    main()
