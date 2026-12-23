#!/usr/bin/env python3
"""Check the prototypes of the window and its location."""
from js_json_adapter import run

EXPECTED = 'Location,Object\ntrue true true\ntrue true false false\nfalse\n'


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/host_parents.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS prototypes of the window and its location')


if __name__ == '__main__':
    main()
