#!/usr/bin/env python3
"""Untyped JavaScript whose calls are all known is as small as its TypeScript.

The operand kinds follow the values through the calls, so converting a string
or a number links no Object.prototype methods and no operator rules."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*args):
    return subprocess.check_output([str(a) for a in args], cwd=ROOT, timeout=120,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def libraries(image):
    details = json.loads(run('build/ziran-compile', 'inspect', image, '--details'))
    return {m['id'] for m in details['modules'] if m['id'].startswith('package://')}


def main():
    with tempfile.TemporaryDirectory(prefix='js-size-') as temp:
        js, ts = Path(temp) / 'js.zx', Path(temp) / 'ts.zx'
        for name, script, typed in (('sum', 'main.js', 'main.ts'),
                                    ('greetings', 'main.js', 'main.ts'),
                                    ('counter', 'main.jsx', 'main.tsx')):
            example = ROOT / 'examples' / name
            run('build/ziran-compile', 'build', example / script, '-o', js)
            run('build/ziran-compile', 'build', example / typed, '-o', ts)
            size, reference = js.stat().st_size, ts.stat().st_size
            print(name, size, reference, flush=True)
            if name != 'counter':  # A view prints nothing.
                assert run('build/ziran-run', js) == run('build/ziran-run', ts), name
            linked = libraries(js) - libraries(ts)
            assert not linked, f'{name}.js links {sorted(linked)}'
            assert size <= reference + 256, f'{name}.js is {size} bytes, TypeScript {reference}'
        # A number prints by itself, as a text does, without the console module.
        for extension in ('js', 'ts'):
            text, value = Path(temp) / f'text.{extension}', Path(temp) / f'number.{extension}'
            text.write_text('console.log("5");\n')
            value.write_text('console.log(5, -0);\n')
            run('build/ziran-compile', 'build', text, '-o', js)
            run('build/ziran-compile', 'build', value, '-o', ts)
            print('console', extension, ts.stat().st_size, js.stat().st_size, flush=True)
            assert run('build/ziran-run', ts) == b'5 -0\n'
            assert ts.stat().st_size <= js.stat().st_size + 256
        # The runner computes two BigInts by itself, without the operator rules.
        big = Path(temp) / 'big.ts'
        big.write_text('function f(a: bigint, b: bigint) { return -(a * b) % 7n < b; }\n'
                       'console.log(f(30n, 4n), BigInt(6) << 70n);\n')
        run('build/ziran-compile', 'build', big, '-o', ts)
        assert run('build/ziran-run', ts) == b'true 7083549724304467820544n\n'
        assert not libraries(ts), libraries(ts)
        # The entry's exports can be called from outside with anything, so a
        # component it exports takes any properties: only the result counts.
        exported = Path(temp) / 'main.jsx'
        exported.write_text('export function Label(props) {\n  return props.start + 1;\n}\n'
                            'console.log(<Label start="5" />);\n')
        run('build/ziran-compile', 'build', exported, '-o', js)
        assert run('build/ziran-run', js) == b'51\n'
    print('PASS untyped JavaScript as small as TypeScript')


if __name__ == '__main__':
    main()
