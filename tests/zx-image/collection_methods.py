#!/usr/bin/env python3
"""Check Map, Set and the weak classes against Node's output, natively and on the web,
and that programs which only fill them from arrays link no language function."""
from js_json_adapter import ROOT, run
from number_methods import compare, modules

LIBRARY = 'package://ziran/javascript/collection-source.'
ORDINARY = '''const ages: Map<string, number> = new Map([["Ana", 30], ["Bo", 25]]);
const seen = new Set<number>([1, 2, 2]);
ages.forEach((age, name) => console.log(name, age));
for (const [name, age] of ages) if (seen.has(age - 24)) console.log(name, ages.size, [...seen].length);
'''

if __name__ == '__main__':
    image = compare('collection')
    source = ROOT / 'build/collection-methods-ordinary.ts'
    source.write_text(ORDINARY)
    small = source.with_suffix('.zx')
    run('build/ziran-compile', 'build', str(source), '-o', str(small))
    linked = [any(name.startswith(LIBRARY) for name in modules(path)) for path in (image, small)]
    if linked != [True, False]:
        raise AssertionError('only changed classes and unusual pairs link ' + LIBRARY)
    if run('build/ziran-run', str(small)) != 'Ana 30\nBo 25\nBo 2 2\n':
        raise AssertionError('ordinary collections')
    print('PASS ordinary collections link no language function')
