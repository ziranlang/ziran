#!/usr/bin/env python3
"""Prepare native provider combinations and fit them offline from portable images."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import ROOT, COMPILER, ENV, artifacts


def check(work, packs, fixture):
    source = ROOT / 'tests/coverage/python/programs' / (fixture + '.py')
    reference = work / 'reference'
    reference.mkdir()
    env = dict(ENV, ZIRAN_WEB_ENGINE='build')
    env.pop('ZIRAN_WEB_PREVIEW', None)
    env.pop('ZIRAN_WEB_PREPARE_PROVIDER', None)

    def build(entry, destination, environment, *prefix):
        subprocess.run([*prefix, COMPILER, 'build', entry, '--target', 'web', '-o', destination / 'client'],
                       env=environment, check=True, cwd=work)

    build(source, reference, dict(env, ZIRAN_WEB_PREPARE_PROVIDER=str(packs)))
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    offline.pop('ZIRAN_WEB_ENGINE')
    for name in ['original', 'edited']:
        if name == 'edited':
            changed = work / source.name
            changed.write_text(source.read_text() + '\nprint("provider edit")\n')
            build(changed, reference, env)
        image = reference / 'client-web.zx'
        page = work / name
        page.mkdir()
        trace = work / 'trace'
        build(image, page, offline, shutil.which('strace'), '-f', '-qq', '-e',
              'trace=execve,execveat,connect', '-o', trace)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual, expected = artifacts(page), artifacts(reference)
        assert actual == expected and len(actual) == 5, [key for key in actual.keys() | expected.keys()
                                                       if actual.get(key) != expected.get(key)]
        native = subprocess.run([COMPILER, 'run', image], cwd=work, env=env, text=True,
                                capture_output=True, check=True, timeout=60)
        assert ('provider edit' in native.stdout) == (name == 'edited')
        (work / (name + '.txt')).write_text(native.stdout)
        subprocess.run(['node', ROOT / 'tests/zx-image/web_browser.mjs', work, name], check=True)
        print(f'PASS {fixture} {name}: offline ZX, five equal artifacts, native and Chromium output', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('packs', type=Path, help='directory containing stock shells')
    args = parser.parse_args()
    for fixture in ['os_current_dir', 'loop_sendfile']:
        with tempfile.TemporaryDirectory(prefix='zx-provider-') as work:
            check(Path(work), args.packs.resolve(), fixture)


if __name__ == '__main__':
    main()
