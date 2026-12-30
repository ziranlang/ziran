#!/usr/bin/env python3
"""console.log prints texts, numbers, booleans and nothing by itself, as Node does.

The JavaScript and TypeScript files are the same programs; console_lines.txt is
Node's output for them. Arguments that may be objects, arrays, symbols or
functions, and a first text with % directives, keep the console module."""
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

# Cases whose arguments the operand kinds prove: they print without the module.
# TypeScript's types also prove the big integer of `10n ** 20n`.
DIRECT = {'js': {0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11}, 'ts': {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}}
# Cases whose console can format %j, so it links JSON: a first text that is not
# a literal, or one with %j, followed by more arguments, or console as a value.
JSON = {14, 19, 20, 21, 22}


def check(extension):
    expected = (ROOT / 'tests/zx-image/console_lines.txt').read_text()
    cases = (ROOT / f'tests/zx-image/console_lines.{extension}').read_text().split('\n// ---\n')
    native, web = [], []
    for index, case in enumerate(cases):
        source = ROOT / f'build/console-lines-{index}.{extension}'
        image, bundle = source.with_suffix('.zx'), source.with_suffix('.mjs')
        source.write_text(case)
        run('build/ziran-compile', 'build', str(source), '-o', str(image))
        run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
            '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(bundle),
            input=DRIVER.replace('IMAGE', repr(str(image))))
        details = json.loads(run('build/ziran-compile', 'inspect', str(image), '--details'))
        console = any(m['id'].endswith('/console.c') for m in details['modules'])
        if console == (index in DIRECT[extension]):
            raise AssertionError((extension, index, 'links' if console else 'lacks', 'console.c'))
        json_linked = any(m['id'].endswith('/json.c') for m in details['modules'])
        if json_linked != (index in JSON):
            raise AssertionError((extension, index, 'links' if json_linked else 'lacks', 'json.c'))
        native.append(run('build/ziran-run', str(image)))
        web.append(run('node', str(bundle)))
    joined = lambda outputs: ''.join(text.rstrip('\n') + '\n' for text in outputs)
    for name, text in (('native', joined(native)), ('web', joined(web))):
        if text != expected:
            lines = [f'{b!r} != {a!r}' for a, b in zip(expected.splitlines(), text.splitlines())
                     if a != b]
            raise AssertionError((extension, name, lines[:5] or text[-300:]))
        print(f'PASS console lines of .{extension}, {name}')


def check_methods():
    """The other methods of console print what console_methods.txt has from Node."""
    source, image = ROOT / 'tests/zx-image/console_methods.mjs', ROOT / 'build/console-methods.zx'
    run('build/ziran-compile', 'source', str(source), '-o', str(image))
    if run('build/ziran-run', str(image)) != source.with_suffix('.txt').read_text():
        raise AssertionError('console methods')
    print('PASS console methods')


def main():
    check('js')
    check('ts')
    check_methods()


if __name__ == '__main__':
    main()
