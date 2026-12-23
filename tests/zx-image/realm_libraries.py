#!/usr/bin/env python3
"""Check that a new realm has its own libraries, interpreted and native."""
from js_json_adapter import ROOT, run

EXPECTED = '''\
,,,,,,,,,
1,1,1
2,3
4
1970-01-01T00:00:00.000Zx-b
true
0
undefined
true undefined
undefined
other 5 undefined
main undefined
later 1,2,1,1 undefined
'''


def main():
    source, base = 'tests/zx-image/realm_libraries.js', ROOT / 'build/realm-libraries'
    image = base.with_suffix('.zx')
    run('build/ziran-compile', 'build', source, '-o', str(image))
    run('build/ziran-compile', 'build', source, '--target', 'native', '-o', str(base))
    for command in (['build/ziran-run', str(image)], [str(base)]):
        output = run(*command)
        if output != EXPECTED:
            raise AssertionError((command[0], output))
    print('PASS libraries of a new realm, interpreted and native')


if __name__ == '__main__':
    main()
