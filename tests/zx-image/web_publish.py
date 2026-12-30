#!/usr/bin/env python3
"""Publish real preview artifacts from both the cache and the SDK without child tools."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_budget import web_workers

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def main():
    _, env = web_workers(1, os.environ)
    with tempfile.TemporaryDirectory(prefix='zx-publish-') as tmp:
        work = Path(tmp)
        env.update(ZIRAN_ROOT=str(ROOT), BUILD_DIR=tmp, ZIRAN_WEB_ENGINE='build')
        source = work / 'entry.lua'
        source.write_text('print(42)\n')
        trace = work / 'calls'

        def build(cache, name, prepare=False):
            stem = work / cache / name
            args = [COMPILER, 'build', source, '--target', 'web', '-o', stem]
            traced = not prepare and shutil.which('strace')
            if traced:
                args = ['strace', '-f', '-e', 'execve', '-o', trace, *args]
            environment = dict(env, XDG_CACHE_HOME=str(work / ('cache-' + cache)),
                               ZIRAN_WEB_PREVIEW='prepare' if prepare else '1')
            if cache == 'cold':
                # An SDK consumer needs neither Node on PATH nor a home emsdk.
                environment.update(PATH=str(work / 'empty'), HOME=str(work / 'empty'))
                if traced:
                    args[0] = traced
            subprocess.run(args, check=True, cwd=ROOT, env=environment)
            if prepare:
                return
            if traced:
                with trace.open() as log:
                    calls = [line[:160] for line in log if 'execve(' in line]
                assert len(calls) == 1, calls[:5]
            html = stem.with_suffix('.html').read_text()
            assert f'./{name}.js' in html and f'./{name}-web.zx' in html
            assert f'./{name}-web.zx' in stem.with_suffix('.js').read_text()
            assert stem.with_suffix('.wasm').read_bytes()[:4] == b'\0asm'
            return {file.name: hashlib.sha256(file.read_bytes()).hexdigest()
                    for file in stem.parent.glob(name + '*')}

        build('warm', 'index', True)
        pack = work / 'ziran-preview.pack'
        assert pack.is_file()
        cached = build('warm', 'custom-name')
        assert build('cold', 'custom-name') == cached
        build('cold', 'index')
        source.write_text('print(43)\n')
        changed = build('cold', 'custom-name')
        assert [name for name in changed if changed[name] != cached[name]] == ['custom-name-web.zx']
        print('PASS prepared and cached publication, custom names and changed image')


if __name__ == '__main__':
    main()
