"""Compare raw and compiled CSS selectors with cssselect2 0.9.0."""
import itertools
import subprocess
import sys
from xml.etree.ElementTree import Element

import cssselect2

values = ['', '-', '-x', 'a', 'A-b', 'a b', 'a\tb', 'a\vb', 'a\fb', 'ba', 'aa b a']
cases = []
expected = []
for op, needle, flag in itertools.product(['=', '~=', '|=', '^=', '$=', '*='],
                                          ['', 'a', 'b', 'a b', ' a', 'A-B'], ['', ' i', ' s']):
    selector = f'[data-x{op}"{needle}"{flag}]'
    test = cssselect2.compile_selector_list(selector)[0].test
    for value in values:
        node = cssselect2.ElementWrapper.from_html_root(Element('div', {'data-x': value}))
        cases.append((selector, value))
        expected.append(int(bool(test(node))))
args = [sys.argv[1], *itertools.chain.from_iterable(cases)]
rows = subprocess.check_output(args, text=True).splitlines()
assert len(rows) == len(cases)
errors = [(case, want, got) for case, want, got in zip(cases, expected, rows)
          if got != f'{want} {want}']
print(f'{len(cases)} cases, {len(errors)} mismatches', errors[:4])
sys.exit(bool(errors))
