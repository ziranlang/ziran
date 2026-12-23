#!/usr/bin/env python3
"""A module that runs before the one that brings a library of the language still has it.

second.ts takes Math as a value, so first.ts reads Math.floor at run time too, although it
starts earlier. The library has to be started for it."""
from js_json_adapter import ROOT, run

if __name__ == '__main__':
    image = ROOT / 'build/library-order.zx'
    run('build/ziran-compile', 'build', 'tests/zx-image/library_order/main.ts', '-o', str(image))
    output = run('build/ziran-run', str(image))
    if output.split() != ['true', 'false', '4']:
        raise AssertionError(output)
    print('PASS a library is started before the first module that uses it')
