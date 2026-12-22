#!/usr/bin/env python3
"""Check number methods against Node's output, natively and on the web, and that
programs with ordinary operands don't link the conversion function."""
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


def main():
    expected = (ROOT / 'tests/zx-image/number_methods.txt').read_text()
    image, bundle = ROOT / 'build/number-methods.zx', ROOT / 'build/number-methods.mjs'
    run('build/ziran-compile', 'build', 'tests/zx-image/number_methods.js', '-o', str(image))
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm', '--target=es2022',
        '--loader:.wasm=binary', '--outfile=' + str(bundle), input=DRIVER.replace('IMAGE', repr(str(image))))
    for name, text in (('native', run('build/ziran-run', str(image))), ('web', run('node', str(bundle)))):
        if text != expected:
            lines = [f'{a!r} != {b!r}' for a, b in zip(expected.splitlines(), text.splitlines()) if a != b]
            raise AssertionError((name, lines[:5] or text[-300:]))
        print(f'PASS number methods, {name}')
    library = 'package://ziran/javascript/number-methods.zx'
    source = ROOT / 'build/number-methods-ordinary.ts'
    source.write_text(ORDINARY)
    ordinary = source.with_suffix('.zx')
    run('build/ziran-compile', 'build', str(source), '-o', str(ordinary))
    if library not in modules(image) or library in modules(ordinary):
        raise AssertionError('only operands to convert link ' + library)
    if run('build/ziran-run', str(ordinary)) != '3.14 3.243f3e0370cdc 3.14159\n':
        raise AssertionError('ordinary number methods')
    print('PASS ordinary number methods link no language function')


if __name__ == '__main__':
    main()
