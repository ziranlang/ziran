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
        'tests/compiler/app_sizes/counter.py': (165_000, True),
        'examples/react/main.tsx': (165_000, False)}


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
            if size > limit or makes and not shared:
                raise AssertionError((app, size, limit, 'shared objects' if makes else ''))


if __name__ == '__main__':
    main()
