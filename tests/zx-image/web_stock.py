#!/usr/bin/env python3
"""Check stock publication against the source builder, with no tools on PATH."""
import hashlib
from itertools import product
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT))
BROWSER = ROOT / 'tests/zx-image/web_engines.mjs'


def artifacts(folder):
    return {file.name: hashlib.sha256(file.read_bytes()).hexdigest() for file in folder.iterdir()}


def compare(work, packs, source, expected):
    output = work / source.stem
    stock = output / 'stock'
    reference = output / 'reference'
    stock.mkdir(parents=True)
    reference.mkdir()
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    trace = output / 'trace'
    offline = dict(ENV, PATH='', ZIRAN_WEB_STOCK=str(packs), XDG_CACHE_HOME=str(output / 'cache'))
    offline.pop('ZIRAN_WEB_ENGINE', None)
    subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                    '-o', trace, *args, stock / 'index'], check=True, env=offline)
    lines = trace.read_text().splitlines()
    assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
    subprocess.run([*args, reference / 'index'], env=dict(ENV, ZIRAN_WEB_ENGINE='build'), check=True)
    actual, wanted = artifacts(stock), artifacts(reference)
    assert actual == wanted, [key for key in actual.keys() | wanted.keys() if actual.get(key) != wanted.get(key)]
    subprocess.run(['node', BROWSER, stock, expected], env=dict(ENV, CHROMIUM=ENV.get('CHROMIUM') or shutil.which('chromium')), check=True)
    print(f'PASS {source.name}: {len(actual)} identical files, no child tools or connections, Chromium', flush=True)


def reject_damaged(work, packs):
    damaged = work / 'damaged'
    damaged.mkdir()
    target = damaged / 'console.pack'
    original = (packs / target.name).read_bytes()
    body = original[64:]
    env = dict(ENV, PATH='', ZIRAN_WEB_STOCK=str(damaged))
    env.pop('ZIRAN_WEB_ENGINE', None)
    args = [COMPILER, 'build', work / 'plain.lua', '--target', 'web', '-o', damaged / 'index']

    def reject(reason):
        result = subprocess.run(args, env=env, text=True, capture_output=True)
        assert result.returncode and reason in result.stderr, result.stderr
        assert not list(damaged.glob('index*'))

    reject('cannot read')
    target.write_bytes(original[:-1])
    reject('checksum mismatch')
    for changed, reason in [
        (body.replace(b'zx-web-v1/', b'zx-web-v2/', 1), 'variant or ABI'),
        (body.replace(b'src/zx/runtime.h', b'src/zx/missing.h', 1), 'missing web SDK input'),
    ]:
        assert changed != body
        target.write_bytes(hashlib.sha256(changed).hexdigest().encode() + changed)
        reject(reason)
    (damaged / 'shell-console.pack').symlink_to(packs / 'shell-console.pack')
    for changed, reason in [(body + b'x', 'invalid web SDK payload'), (body[:-1], 'truncated web engine')]:
        target.write_bytes(hashlib.sha256(changed).hexdigest().encode() + changed)
        reject(reason)
    print('PASS rejected missing, damaged, mismatched, stale, extra and truncated pack data', flush=True)


def variants(work, packs):
    for view, wait, pattern in product([False, True], repeat=3):
        name = ('view' if view else 'console') + ('-async' if wait else '') + ('-patterns' if pattern else '')
        if name in ('console', 'console-async', 'view'):
            continue
        source = work / f'{name}.tsx'
        text = 'const x = /4/.test("42") ? 42 : 0;' if pattern else 'const x = 42;'
        text += ('async function run(){console.log(await Promise.resolve(x))} run();'
                 if wait else 'console.log(x);')
        if view:
            text += 'export default <window title="example" w={200} h={200}><p>{x}</p></window>;'
        source.write_text(text + '\n')
        compare(work, packs, source, '42')


def main():
    with tempfile.TemporaryDirectory(prefix='zx-stock-test-') as tmp:
        work = Path(tmp)
        packs = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else work / 'packs'
        if len(sys.argv) == 1:
            subprocess.run(['node', '--experimental-transform-types', ROOT / 'tools/web/stock.ts', packs], check=True)
        for name, code in [('plain.lua', 'print(42)'), ('plainjs.ts', 'console.log(42)'),
                           ('waiting.ts', 'async function run(){console.log(await Promise.resolve(42))} run();')]:
            source = work / name
            source.write_text(code + '\n')
            compare(work, packs, source, '42')
        compare(work, packs, ROOT / 'examples/counter/main.tsx', 'count: 0')
        reject_damaged(work, packs)
        variants(work, packs)


if __name__ == '__main__':
    main()
