#!/usr/bin/env python3
"""Compare the explicit portable JSON adapter with Node on native and web ZX."""
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def run(*args, **kwargs):
    # A program in the checkout imports SDK packages without a manifest of its own.
    kwargs.setdefault('env', {**os.environ, 'ZIRAN_ROOT': str(ROOT)})
    result = subprocess.run(args, cwd=ROOT, text=True, capture_output=True, **kwargs)
    if result.returncode:
        error = '\n'.join(line[:400] for line in result.stderr.splitlines())
        raise RuntimeError(f'{args}: {error}')
    return result.stdout


def compare(name, actual, expected):
    if actual != expected:
        a, e = actual.splitlines(), expected.splitlines()
        differences = [(i + 1, x, y) for i, (x, y) in enumerate(zip(a, e)) if x != y]
        raise AssertionError((name, len(a), len(e), differences[:8]))


def main(fixture_name):
    fixture = ROOT / "tests/zx-image" / fixture_name
    stem = Path(fixture_name).stem.replace("_", "-")
    image = ROOT / "build" / (stem + ".zx")
    bundle = ROOT / "build" / (stem + "-driver.mjs")
    source = fixture.read_text()
    if fixture_name != "js_json_adapter.mjs":
        reference = ("const print=console.log;\n" +
                     source.replace("import { print } from \"ziran\";\n", "").replace("export function main", "function main") +
                     "\nmain();")
    else:
        end = source.index('const J = getJSON();') + len('const J = getJSON();')
        reference = '''const print=console.log; const J=JSON;
    const stringifyValue=JSON.stringify;
    const parseSafe=text=>{try{return {ok:true,value:JSON.parse(text),error:""}}catch{return {ok:false,value:undefined,error:"invalid JSON"}}};
    ''' + source[end:] + '\nmain();'
    expected = run('node', '--input-type=module', '--eval', reference)
    run('build/ziran-compile', 'build', str(fixture), '-o', str(image))
    actual = run('build/zx-core', str(image))
    compare('native JSON differential', actual, expected)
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
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm', '--target=es2022',
        '--loader:.wasm=binary', '--sourcefile=js-json-adapter-driver.ts',
        '--outfile=' + str(bundle), input=driver)
    actual = run('node', str(bundle))
    compare('web JSON differential', actual, expected)
    print(f'JSON adapter: {len(expected.splitlines())} matching output lines, Node/native/web')


if __name__ == '__main__':
    for fixture_name in ("js_json_adapter.mjs", "js_json_lowering.mjs", "js_json_cases.mjs", "js_json_blocks.mjs", "js_json_documents.mjs", "js_json_plain.mjs"):
        main(fixture_name)
