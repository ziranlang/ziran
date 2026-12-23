#!/usr/bin/env python3
"""Check that the scripts of a page run as JavaScript."""
from js_json_adapter import run

EXPECTED = '''defined
1
2 true
a undefined NaN undefined
2
1
true
handler true
listener true
true true 4
2 2 2 number
3
2 false undefined
1 2 3 6 3 3
TypeError 1
ReferenceError
1
error event Identifier 'own' has already been declared
error event Identifier 'own' has already been declared
error event Identifier 'own' has already been declared
2 undefined
6
null undefined true
ReferenceError
error event lost
end
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/page_scripts.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS scripts of a page')


if __name__ == '__main__':
    main()
