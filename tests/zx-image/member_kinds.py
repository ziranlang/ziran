#!/usr/bin/env python3
"""Members of untyped parameters hold what every call gives them.

Each case passes a value of another kind wherever the parameter's object can
escape, be written, spread, read by a computed name or come from an unknown
place, so a member taken as a number would print a wrong result."""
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


def check(extension, expected_name):
    """Every case is its own program, so one case cannot keep the operator
    rules for another."""
    expected = (ROOT / 'tests/zx-image' / expected_name).read_text()
    cases = (ROOT / f'tests/zx-image/member_kinds.{extension}').read_text().split('\n// ---\n')
    native, web = [], []
    for index, case in enumerate(cases):
        source = ROOT / f'build/member-kinds-{index}.{extension}'
        image, bundle = source.with_suffix('.zx'), source.with_suffix('.mjs')
        source.write_text(case)
        run('build/ziran-compile', 'build', str(source), '-o', str(image))
        run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
            '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(bundle),
            input=DRIVER.replace('IMAGE', repr(str(image))))
        if index == 0:
            # The first case is all numbers: it needs no operator rules.
            details = json.loads(run('build/ziran-compile', 'inspect', str(image), '--details'))
            rules = ('operators.c', 'operands.c', 'object-prototype.c')
            linked = [m['id'] for m in details['modules'] if m['id'].endswith(rules)]
            assert not linked, (extension, linked)
        native.append(run('build/ziran-run', str(image)))
        web.append(run('node', str(bundle)))
    joined = lambda outputs: ''.join(text.rstrip('\n') + '\n' for text in outputs)
    for name, text in (('native', joined(native)), ('web', joined(web))):
        if text != expected:
            lines = [f'case {i}: {b!r} != {a!r}' for i, (a, b) in
                     enumerate(zip(expected.splitlines(), text.splitlines())) if a != b]
            raise AssertionError((extension, name, lines[:5] or text[-300:]))
        print(f'PASS member kinds of .{extension}, {name}')


def main():
    check('js', 'member_kinds.txt')
    check('jsx', 'member_kinds_jsx.txt')


if __name__ == '__main__':
    main()
