#!/usr/bin/env python3
"""Compare the functions Symbol and BigInt with Node's: interpreted, native and on the web."""
from js_json_adapter import ROOT, run
from symbol_statics import DRIVER


def main():
    source, base = 'tests/zx-image/plain_constructors.ts', ROOT / 'build/plain-constructors'
    image, bundle = base.with_suffix('.zx'), base.with_suffix('.mjs')
    expected = run('node', '--experimental-transform-types', '--no-warnings', source)
    run('build/ziran-compile', 'build', source, '-o', str(image))
    run('build/ziran-compile', 'build', source, '--target', 'native', '-o', str(base))
    run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
        '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(bundle),
        input=DRIVER.replace('IMAGE', repr(str(image))))
    for name, command in (('interpreted', ['build/ziran-run', str(image)]), ('native', [str(base)]),
                          ('web', ['node', str(bundle)])):
        output = run(*command)
        if output != expected:
            raise AssertionError((name, output, expected))
    print('PASS Symbol and BigInt, interpreted, native and web')


if __name__ == '__main__':
    main()
