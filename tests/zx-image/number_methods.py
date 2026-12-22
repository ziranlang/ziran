#!/usr/bin/env python3
"""Check number methods against Node's output, natively and on the web, and that
programs with ordinary operands don't link the conversion functions."""
import json

from function_methods import DRIVER
from js_json_adapter import ROOT, run

ORDINARY = '''const price: number = 3.14159;
const digits: number = 2;
console.log(price.toFixed(digits), price.toString(16), `${price}`);
'''


def modules(image):
    listing = json.loads(run('build/ziran-compile', 'inspect', str(image), '--graph'))
    return [module['identity'] for module in listing['modules']]


def compare(kind):
    """Run tests/zx-image/KIND_methods.js on both engines."""
    source = ROOT / f'tests/zx-image/{kind}_methods.js'
    expected = source.with_suffix('.txt').read_text()
    image, bundle = ROOT / f'build/{kind}-methods.zx', ROOT / f'build/{kind}-methods.mjs'
    run('build/ziran-compile', 'build', str(source), '-o', str(image))
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm', '--target=es2022',
        '--loader:.wasm=binary', '--outfile=' + str(bundle), input=DRIVER.replace('IMAGE', repr(str(image))))
    for name, text in (('native', run('build/ziran-run', str(image))), ('web', run('node', str(bundle)))):
        if text != expected:
            lines = [f'{a!r} != {b!r}' for a, b in zip(expected.splitlines(), text.splitlines()) if a != b]
            raise AssertionError((name, lines[:5] or text[-300:]))
        print(f'PASS {kind} methods, {name}')
    return image


def ordinary(kind, image, program, expected):
    """Plain operands need no language function, other operands do."""
    library = f'package://ziran/javascript/{kind}-methods.'
    source = ROOT / f'build/{kind}-methods-ordinary.ts'
    source.write_text(program)
    small = source.with_suffix('.zx')
    run('build/ziran-compile', 'build', str(source), '-o', str(small))
    linked = [any(name.startswith(library) for name in modules(path)) for path in (image, small)]
    if linked != [True, False]:
        raise AssertionError('only operands to convert link ' + library)
    if run('build/ziran-run', str(small)) != expected:
        raise AssertionError(f'ordinary {kind} methods')
    print(f'PASS ordinary {kind} methods link no language function')


if __name__ == '__main__':
    ordinary('number', compare('number'), ORDINARY, '3.14 3.243f3e0370cdc 3.14159\n')
