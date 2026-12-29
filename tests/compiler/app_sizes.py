#!/usr/bin/env python3
"""Keep small apps small: a window with one button in TypeScript and in Python, and the
React example. A limit is the size when it was set and a few percent."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
# Bytes of the image, and whether it can need the shared objects of plain values.
APPS = {'tests/compiler/app_sizes/counter.tsx': (11_500, False),
        # The counter that docs/python.md compares: it mounts its component itself. React's
        # shortcuts for unchanged parts and repeated styles brought it to 50,660 bytes.
        'tests/compiler/app_sizes/root.tsx': (52_000, False),
        'tests/compiler/app_sizes/counter.py': (15_000, True),
        'tests/compiler/app_sizes/fields.ts': (2_400, False),
        'tests/compiler/app_sizes/lists.ts': (35_000, True),
        # A list's method calls its callback, which needs no methods of functions.
        'tests/compiler/app_sizes/callback.js': (1_000, False),
        # A value of unknown type can be a function, whose text needs them.
        'tests/compiler/app_sizes/function_text.js': (40_000, True),
        # It asks JavaScript for nothing else. Decoding strings, numbers and object fields
        # in one pass brought it to 111,144 bytes.
        'tests/compiler/app_sizes/json.ts': (114_500, True),
        # 167,688 bytes, with the style sheets and React features added since 23 December.
        # Material's helpers use operators on values of unknown type, which need them.
        'examples/react/main.tsx': (172_500, True)}
OUTPUT = {'tests/compiler/app_sizes/fields.ts': '1 x\n2 5 true\n',
          'tests/compiler/app_sizes/lists.ts': '2,4\n',
          'tests/compiler/app_sizes/callback.js': '1 4\n',
          'tests/compiler/app_sizes/function_text.js': 'function f() { [native code] }|2\n',
          'tests/compiler/app_sizes/json.ts': '{"a":[1,"b"]} 2\n'}


def run(*args):
    return subprocess.check_output([str(a) for a in args], cwd=ROOT, text=True, timeout=120,
                                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))


def main():
    with tempfile.TemporaryDirectory(prefix='app-sizes-') as temp:
        image = Path(temp) / 'app.zx'
        for app, (limit, shared) in APPS.items():
            run('build/ziran-compile', 'build', app, '-o', image)
            size = image.stat().st_size
            modules = json.loads(run('build/ziran-compile', 'inspect', image, '--details'))['modules']
            makes = any(m['id'].endswith('javascript/parents.c') for m in modules)
            print(app, size, 'bytes')
            if app in OUTPUT and run('build/ziran-run', image) != OUTPUT[app]:
                raise AssertionError(f'{app} gives other results')
            if size > limit:
                raise AssertionError(f'{app} is over {limit} bytes')
            if makes and not shared:
                raise AssertionError(f'{app} brings the shared objects of plain values')


if __name__ == '__main__':
    main()
