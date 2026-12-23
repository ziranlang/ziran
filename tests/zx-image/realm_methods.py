#!/usr/bin/env python3
"""Check that a new realm has the methods of plain values."""
from js_json_adapter import ROOT, run

EXPECTED = '[object Object] true Symbol(a) true 10 3 bound f [object Array] 2\ntrue true true\n'


def main():
    image = ROOT / 'build/realm-methods.zx'
    run('build/ziran-compile', 'build', 'tests/zx-image/realm_methods.js', '-o', str(image))
    output = run('build/ziran-run', str(image))
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS methods in a new realm')


if __name__ == '__main__':
    main()
