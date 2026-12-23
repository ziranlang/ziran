#!/usr/bin/env python3
"""Check that calls that are too deep end the same way in the runner and on the web."""
from js_json_adapter import ROOT, run
from symbol_statics import DRIVER

DEEP = 'stack overflow (function call depth exceeded)'
PROGRAMS = {
    'tests/zx-image/too_deep.ts':
        f'true {DEEP}\ntrue Maximum call stack size exceeded\ntrue {DEEP}\n',
    'tests/coverage/python/programs/recursion_error.py': None}


def main():
    base = ROOT / 'build/too-deep'
    image, bundle = base.with_suffix('.zx'), base.with_suffix('.mjs')
    for source, expected in PROGRAMS.items():
        run('build/ziran-compile', 'build', source, '-o', str(image))
        run('node_modules/.bin/esbuild', '--bundle', '--platform=node', '--format=esm',
            '--target=es2022', '--loader:.wasm=binary', '--outfile=' + str(bundle),
            input=DRIVER.replace('IMAGE', repr(str(image))))
        for command in (['build/ziran-run', str(image)], ['node', str(bundle)]):
            output = run(*command)
            expected = expected or output
            if output != expected:
                raise AssertionError((source, command[0], output, expected))
    print('PASS calls that are too deep, interpreted and web')


if __name__ == '__main__':
    main()
