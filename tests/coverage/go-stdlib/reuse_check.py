#!/usr/bin/env python3
"""Focused regression check: Go stdlib examples reuse the shared C99 modules.

Builds the suite's encoding/json and time examples with the current compiler
and requires each image to link its expected shared module id exactly once,
read from build/ziran-compile inspect --details as in
tests/compiler/app_sizes.py.

Run from the SDK root: python3 tests/coverage/go-stdlib/reuse_check.py
"""
import json
import os
from pathlib import Path
import subprocess
import tempfile

here = Path(__file__).resolve().parent
root = here.parents[2]

# One existing example per import, and the shared C99 module its image links.
PROBES = {
    'programs/json.go': 'package://ziran/json/reader.c',
    'programs/time.go': 'package://ziran/time/instants.c',
}


def run(*args):
    return subprocess.check_output([str(a) for a in args], cwd=root, text=True,
                                   timeout=120,
                                   env=dict(os.environ, ZIRAN_ROOT=str(root)))


def main():
    compiler = root / 'build/ziran-compile'
    if not compiler.exists():
        raise SystemExit('missing build/ziran-compile; run make first')
    with tempfile.TemporaryDirectory(prefix='go-stdlib-reuse-') as temp:
        image = Path(temp) / 'probe.zx'
        for program, shared in PROBES.items():
            run(compiler, 'build', here / program, '-o', image)
            details = json.loads(run(compiler, 'inspect', image, '--details'))
            name = Path(program).stem
            links = sum(module['id'] == shared for module in details['modules'])
            if links != 1:
                raise SystemExit(name + ' links ' + shared + ' ' + str(links) + ' times')
            print('pass', name, shared)


if __name__ == '__main__':
    main()
