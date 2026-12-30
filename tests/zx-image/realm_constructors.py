#!/usr/bin/env python3
"""Check createRealm library identity and keep unused realm imports free."""
from pathlib import Path
from tempfile import TemporaryDirectory

from js_json_adapter import ROOT, run

EXPECTED = '''\
true true
RegExp function true true false true true
Date function true true false true true
Promise function true true false true true
true
true true false
1970-01-01T00:00:00.000Z true false
true false
42
'''


def main():
    with TemporaryDirectory() as folder:
        source = Path(folder, 'single.js')
        image = Path(folder, 'single.zx')
        # Keep the filename and line number identical to compare image bytes.
        statement = 'console.log([1, 2].length);\n'
        source.write_text(statement)
        run('build/ziran-compile', 'build', str(source), '-o', str(image))
        single = image.read_bytes()
        source.write_text('import { createRealm } from "ziran"; ' + statement)
        run('build/ziran-compile', 'build', str(source), '-o', str(image))
        data = image.read_bytes()
        if single != data:
            raise AssertionError(f'Unused realm import changed image ({len(single)} vs {len(data)} bytes)')
        for library in (b'regexp.c', b'date.c', b'promise.c', b'startRealm'):
            if library in data:
                raise AssertionError(f'Unused realm pulled in {library!r}')

        fixture = ROOT / 'tests/zx-image/realm_constructors.js'
        image = Path(folder, 'constructors.zx')
        run('build/ziran-compile', 'build', str(fixture), '-o', str(image))
        output = run('build/ziran-run', str(image))
        if output != EXPECTED:
            raise AssertionError(output)
    print('PASS createRealm constructors and unused import')


if __name__ == '__main__':
    main()
