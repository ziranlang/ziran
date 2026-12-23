#!/usr/bin/env python3
"""Python programs using types match CPython and link only the object model and the operator rules."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ('types_mapping', 'types_aliases', 'types_namespace', 'typing_aliases', 'pprint_records')
# Python's values need the object model and the operator rules, never the
# methods of JavaScript's wrappers or functions. repr() tests characters with a
# pattern, which needs no translator. operators.c and reflect.c convert values
# to numbers through number.h, which shares one numeric text reader in
# string-number.c instead of compiling a copy into each of them.
ALLOWED = {'object.c', 'reflect.c', 'operands.c', 'operators.c', 'regexp.c',
           'string-number.c', 'parents.c'}


def run(*args):
    return subprocess.check_output([str(a) for a in args], cwd=ROOT, text=True, timeout=120,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def main():
    prefix = 'package://ziran/javascript/'
    with tempfile.TemporaryDirectory(prefix='python-types-') as temp:
        for name in PROGRAMS:
            source = ROOT / 'tests/coverage/python/programs' / (name + '.py')
            image = Path(temp) / (name + '.zx')
            run('build/ziran-compile', 'build', source, '--target', 'zx', '-o', image)
            if run('build/ziran-run', image) != run(sys.executable, '-I', source):
                raise AssertionError(f'{name} differs from CPython')
            details = json.loads(run('build/ziran-compile', 'inspect', image, '--details'))
            linked = {m['id'][len(prefix):] for m in details['modules'] if m['id'].startswith(prefix)}
            if linked - ALLOWED:
                raise AssertionError(f'{name} links {sorted(linked - ALLOWED)}')
    print(f'{len(PROGRAMS)} Python types programs matched CPython.')


if __name__ == '__main__':
    main()
