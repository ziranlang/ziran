#!/usr/bin/env python3
"""A program and an application that it opens each have a class 128 of their own.

Both images name a different parent for that number. The application runs in a
runtime of its own, so neither sees the other's."""
import hashlib
import json
import os
import subprocess
import tempfile
from pathlib import Path

from js_json_adapter import ROOT, compare, run
from parents import name_parents

NAME = 'parents-guest'


def build(program, folder):
    image = folder / f'{program}.zx'
    run('build/ziran-compile', 'build', f'tests/zx-image/{program}.ts', '-o', str(image),
        env={**os.environ, 'ZIRAN_ROOT': str(ROOT)})
    name_parents(image, ((128, 'tag_parent', 0, ('tag',)),), True)
    return image


def install(image, apps):
    revision = apps / NAME / 'revisions/1'
    revision.mkdir(parents=True)
    (apps / NAME / 'current').symlink_to('revisions/1')
    data = image.read_bytes()
    (revision / 'artifact.zx').write_bytes(data)
    (revision / 'install.json').write_text(json.dumps({
        'id': NAME, 'artifact': 'artifact.zx', 'sequence': 1, 'api': 1,
        'sha256': hashlib.sha256(data).hexdigest()}))


def main():
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        install(build('parents_guest', folder), folder / 'apps')
        host = build('parents_host', folder)
        done = subprocess.run(['build/ziran-run', str(host)], cwd=ROOT, text=True,
                              capture_output=True, timeout=60,
                              env={**os.environ, 'ZIRAN_APPS_ROOT': str(folder / 'apps')})
        if done.returncode:
            raise AssertionError(done.stderr[:600])
        # Each parent is made once, so the later texts change neither.
        compare('parents_apps', done.stdout, 'host\nguest\nguest host\n')
    print('PASS parents of an opened application')


if __name__ == '__main__':
    main()
