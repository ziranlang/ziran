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
        for name in ('sum', 'greetings'):
            example = ROOT / 'examples' / name
            run('build/ziran-compile', 'build', example / 'main.js', '-o', js)
            run('build/ziran-compile', 'build', example / 'main.ts', '-o', ts)
            size, reference = js.stat().st_size, ts.stat().st_size
            print(name, size, reference, flush=True)
            assert run('build/ziran-run', js) == run('build/ziran-run', ts), name
            linked = libraries(js) - libraries(ts)
            assert not linked, f'{name}.js links {sorted(linked)}'
            assert size <= reference + 256, f'{name}.js is {size} bytes, TypeScript {reference}'
    print('PASS untyped JavaScript as small as TypeScript')


if __name__ == '__main__':
    main()
