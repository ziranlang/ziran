#!/usr/bin/env python3
"""Check the custom elements of a page, and classes that override members of the host's."""
from js_json_adapter import run

EXPECTED = '''2,true,true,a-a,true
q,,5
base+c,true,true
9
T8,4,
1,true,f-f
g,true,g-g,g
true,true,true,true,false,,false
Illegal constructor
Illegal constructor
gone,false
1,true,false
k,d,heard
1,1,b!
1,this method needs an object of its class
true
'''


def main():
    output = run('build/ziran-compile', 'run', 'tests/zx-image/custom_elements.ts')
    if output != EXPECTED:
        raise AssertionError(output)
    print('PASS custom elements of a page')


if __name__ == '__main__':
    main()
