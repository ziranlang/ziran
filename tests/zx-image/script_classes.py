#!/usr/bin/env python3
"""Check classes that a page's script makes and the page reads."""
from js_json_adapter import run

EXPECTED = '''true true
Made true true
2 5 a
Next 6 true a,b
9 10
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/script_classes.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print("PASS classes of a page's script")


if __name__ == '__main__':
    main()
