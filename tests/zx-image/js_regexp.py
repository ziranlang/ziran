#!/usr/bin/env python3
"""Node differential for the image-linked RegExp adapter (core/native/web).

Build the SDK first. This script uses its existing build/ and never rebuilds it.
--reference-only validates the shared corpus with Node without compiling images.
"""
import argparse
import json
import os
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def run(*args, input=None):
    result = subprocess.run(
        [str(arg) for arg in args], cwd=ROOT, text=True, input=input,
        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        env=dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_REGEXP_MODULE='1'),
    )
    if result.returncode:
        raise RuntimeError(f'{args}: exit {result.returncode}\n{result.stderr[-6000:]}')
    return result.stdout


def compare(name, actual, expected):
    if actual == expected:
        return
    observed, reference = actual.splitlines(), expected.splitlines()
    differences = [
        (index + 1, observed[index] if index < len(observed) else '<missing>',
         reference[index] if index < len(reference) else '<extra>')
        for index in range(max(len(observed), len(reference)))
        if (observed[index] if index < len(observed) else None)
        != (reference[index] if index < len(reference) else None)
    ]
    raise AssertionError(f'{name}: {len(differences)} differing lines: {differences[:8]}')


# Output that must be Node's. js_regexp_limits.js checks its own answers: a browser can
# run some of the patterns that the engine refuses.
PROGRAMS = ('js_regexp_methods.js', 'js_regexp_patterns.js', 'js_regexp_typed.ts')
LIMITS = 'js_regexp_limits.js'


def images(name, expected, web=True):
    program = ROOT / 'tests/zx-image' / name
    stem = program.stem.replace('_', '-')
    image, native = ROOT / f'build/{stem}.zx', ROOT / f'build/{stem}-native'
    driver = ROOT / f'build/{stem}-driver.mjs'
    run('build/ziran-compile', 'build', program, '-o', image)
    run('build/ziran-compile', 'build', image, '--target', 'native', '-o', native)
    compare(f'core {name}', run('build/ziran-run', image), expected)
    compare(f'native {name}', run(native), expected)
    if not web:
        return
    source = f'''
import fs from "node:fs";
import {{decode}} from "./src/zx/format.ts";
import {{installReader}} from "./src/zx/reader.ts";
import reader from "./build/zx-reader.wasm";
import {{Runtime}} from "./src/platform/web/runtime.ts";
installReader(reader);
const program = decode(fs.readFileSync({json.dumps(str(image))}));
const adapters = program.modules.filter(m =>
  program.strings[m.id].endsWith("javascript/regexp.c"));
if (adapters.length !== 1) throw Error("expected one compiled RegExp adapter");
const output = [];
const runtime = new Runtime(program, {{
  write(text, kind) {{output.push(kind === "line" ? text + "\\n" : text);}}
}});
await runtime.start();
process.stdout.write(output.join(""));
'''
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
        '--target=es2022', '--loader:.wasm=binary', '--sourcefile=js-regexp-driver.ts',
        '--outfile=' + str(driver), input=source)
    compare(f'web {name}', run('node', driver), expected)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference-only', action='store_true')
    args = parser.parse_args()
    # These features are requirements of the corpus, never optional skips.
    run('node', '--input-type=module', '--eval', 'new RegExp("[a&&a]", "v");')
    expected = run('node', '--input-type=module', '--eval',
                   'import {cases} from "./tests/zx-image/js_regexp_cases.mjs";'
                   'cases(RegExp, console.log);')
    count = expected.splitlines()[-1]
    if not count.startswith('cases:') or int(count[6:]) < 150:
        raise AssertionError('RegExp reference corpus did not finish')
    if args.reference_only:
        print(f'Node RegExp reference: {count}; no SDK build or image execution')
        return
    images('js_regexp.mjs', expected)
    for name in PROGRAMS:
        images(name, run('node', '--experimental-transform-types', '--no-warnings',
                         ROOT / 'tests/zx-image' / name))
    images(LIMITS, 'limits as listed\n', web=False)
    print(f'RegExp adapter: {count} and {len(PROGRAMS)} programs matching on core, '
          'native and web, limits as listed')


if __name__ == '__main__':
    main()
