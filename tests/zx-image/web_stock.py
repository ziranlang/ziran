#!/usr/bin/env python3
"""Check stock publication against the source builder, with no tools on PATH."""
import argparse
import hashlib
from itertools import product
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT))
BROWSER = ROOT / 'tests/zx-image/web_engines.mjs'


def artifacts(folder):
    return {file.name: hashlib.sha256(file.read_bytes()).hexdigest() for file in folder.iterdir()}


def compare(work, packs, source, expected, *, view=False, preview=False, document=False):
    output = work / source.stem
    stock = output / 'stock'
    reference = output / 'reference'
    stock.mkdir(parents=True)
    reference.mkdir()
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    trace = output / 'trace'
    env = dict(ENV)
    env.pop('ZIRAN_WEB_PREVIEW', None)
    env.pop('ZIRAN_WEB_DOCUMENT', None)
    if document and not preview:
        env['ZIRAN_WEB_DOCUMENT'] = 'runtime'
    if preview:
        env['ZIRAN_WEB_PREVIEW'] = '1'
    offline = dict(env, PATH='', HOME=str(output), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(output / 'cache'))
    offline.pop('ZIRAN_WEB_ENGINE', None)
    subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                    '-o', trace, *args, stock / 'index'], check=True, env=offline)
    lines = trace.read_text().splitlines()
    assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
    subprocess.run([*args, reference / 'index'], env=dict(env, ZIRAN_WEB_ENGINE='build'), check=True)
    actual, wanted = artifacts(stock), artifacts(reference)
    assert actual == wanted, [key for key in actual.keys() | wanted.keys()
                              if actual.get(key) != wanted.get(key)]
    standalone = output / 'standalone.zx'
    subprocess.run([COMPILER, 'build', source, '-o', standalone], env=offline, check=True)
    image = stock / 'index-web.zx'
    assert image.read_bytes() == standalone.read_bytes(), source
    if not view and not document:
        native = subprocess.run([ROOT / 'build/ziran-run', image], env=offline,
                                text=True, capture_output=True, check=True, timeout=30)
        assert expected in native.stdout.splitlines(), (native.stdout, native.stderr)
    edit = []
    if preview:
        updated = 'changed view' if view else '73'
        text = source.read_text().replace(expected, updated)
        if source.stem == 'console':
            # A console already has an engine. Merely printing this string
            # should not trigger the document gesture provider reload.
            text += 'console.log("onPinch");\n'
        source.write_text(text)
        changed = output / 'changed.zx'
        subprocess.run([COMPILER, 'build', source, '-o', changed], env=offline, check=True)
        edit = [changed, updated]
    browser = ENV.get('CHROMIUM') or shutil.which('chromium')
    subprocess.run(['node', BROWSER, stock, expected, *edit],
                   env=dict(ENV, CHROMIUM=browser), check=True)
    print(f'PASS {source.name}: {len(actual)} identical files, no child tools or connections, Chromium', flush=True)


def document(work, packs, preview):
    page = work / 'page.ts'
    page.write_text("const el = document.createElement('p'); el.textContent = '42'; console.log(el.textContent);\n")
    compare(work, packs, page, '42', preview=preview, document=True)
    name = 'preview-document.pack' if preview else 'runtime-document.pack'
    body = (packs / name).read_bytes()[64:]
    assert b'build/zx-reader.wasm' not in body
    header = b'src/zx/heap.h'
    at = body.index(header) + len(header)
    assert body[at:at + 64] == hashlib.sha256((ROOT / header.decode()).read_bytes()).hexdigest().encode()
    damaged = work / 'stale-reader'
    damaged.mkdir()
    body = body[:at] + b'0' * 64 + body[at + 64:]
    (damaged / name).write_bytes(hashlib.sha256(body).hexdigest().encode() + body)
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    env.update(PATH='', ZIRAN_WEB_STOCK=str(damaged))
    if preview:
        env['ZIRAN_WEB_PREVIEW'] = '1'
    else:
        env['ZIRAN_WEB_DOCUMENT'] = 'runtime'
    output = work / 'page/stock'
    before = artifacts(output)
    result = subprocess.run([COMPILER, 'build', page, '--target', 'web', '-o', output / 'index'],
                            env=env, capture_output=True)
    assert result.returncode and b'stale web SDK input: ' + header in result.stderr, result.stderr
    assert artifacts(output) == before
    print('PASS rejected stale reader header in', name, flush=True)


def reject_source_tools(work, packs):
    # Explicit stock builds must reject incompatible settings before starting
    # the source packager, including for scripts and standalone runners.
    output = work / 'offline-only'
    output.mkdir()
    (output / 'index.html').write_text('prior output')
    before = artifacts(output)
    trace = work / 'trace'
    base = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    base.update(PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs))
    for name, text, settings in [
        ('plain.ts', 'console.log(42);', {'CPATH': str(work)}),
        ('preview.ts', 'console.log(42);', {'C_INCLUDE_PATH': str(work), 'ZIRAN_WEB_PREVIEW': '1'}),
        ('runner.ts', 'console.log(42);', {'EMCC_CFLAGS': '-O2', 'ZIRAN_WEB_RUNNER': '1'}),
        ('page.html', '<script>console.log(42)</script>', {'CPATH': str(work)}),
        ('storage.ts', "import {service} from 'ziran';console.log(service('storage')('{}'));",
         {'ZIRAN_WASM_CC': 'clang'}),
    ]:
        source = work / name
        source.write_text(text + '\n')
        result = subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                                 '-o', trace, COMPILER, 'build', source, '--target', 'web', '-o', output / 'index'],
                                env=dict(base, **settings), capture_output=True)
        events = trace.read_text().splitlines()
        assert len(events) == 1 and 'execve(' in events[0], (name, events[:5])
        assert result.returncode and b'ZIRAN_WEB_ENGINE=build' in result.stderr, (name, result.stderr)
        assert artifacts(output) == before
    print('PASS explicit stock settings refuse source tools and preserve prior output', flush=True)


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
    offset = body.index(b'src/zx/runtime.h') + len(b'src/zx/runtime.h')
    for changed, reason in [
        (body[:offset] + b'0' * 64 + body[offset + 64:], 'stale web SDK input'),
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
    # Replace the JS provider with an empty chunk, preserving the Wasm chunk.
    at = 0

    def chunk():
        nonlocal at
        length = shift = 0
        while True:
            byte = body[at]
            at += 1
            length |= (byte & 127) << shift
            if byte < 128:
                break
            shift += 7
        at += length
        return length

    chunk()
    while chunk():
        at += 64
    start = at
    assert chunk() > 0
    changed = body[:start] + b'\0' + body[at:]
    target.write_bytes(hashlib.sha256(changed).hexdigest().encode() + changed)
    reject('invalid web SDK payload')
    target.write_bytes(original)
    env['ZIRAN_WEB_WAITS'] = 'invalid'
    reject('ZIRAN_WEB_WAITS must be 0 or 1')
    env['ZIRAN_WEB_WAITS'] = '0'
    reject('missing web SDK pack')
    env['ZIRAN_WEB_WAITS'] = '1'
    subprocess.run(args, env=env, check=True)
    assert {k: v for k, v in artifacts(damaged).items() if k.startswith('index')} == artifacts(work / 'plain/stock')
    print('PASS rejected missing provider, stale inputs, wrong ABI and malformed packs', flush=True)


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
            text += 'export default <window title="example" w={200} h={200}><p>stock view {x}</p></window>;'
        source.write_text(text + '\n')
        compare(work, packs, source, 'stock view 42' if view else '42', view=view)


def locales(work, packs):
    # Locale helpers include package-selected functions. A suspending engine
    # interprets these even when the package supplied a compilation list.
    for view in [False, True]:
        source = work / ('localview.tsx' if view else 'local.ts')
        source.write_text(
            'async function show(){console.log(await Promise.resolve(42))} show();'
            'const formatted = (42000).toLocaleString("en-US");' +
            ('export default <window title="example" w={200} h={200}><p>{formatted}</p></window>;'
             if view else 'console.log(formatted);'))
        compare(work, packs, source, '42,000', view=view)


def check_cached_preview(work, packs):
    # A source build can leave both a per-output record and a shared editor host.
    # Neither should serve a later request for a specific stock directory.
    source = work / 'warm.ts'
    source.write_text('console.log(42)')
    output = work / 'warm'
    empty = work / 'empty'
    empty.mkdir()
    env = dict(ENV, ZIRAN_WEB_PREVIEW='1', XDG_CACHE_HOME=str(work / 'warm-cache'))
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    subprocess.run([*args, output / 'index'], env=dict(env, ZIRAN_WEB_ENGINE='build'), check=True)
    initial = artifacts(output)
    source.write_text('console.log(73)')
    env.pop('ZIRAN_WEB_ENGINE', None)
    trace = work / 'warm-trace'
    for folder in [output, work / 'other']:
        result = subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                                 '-o', trace, *args, folder / 'index'], capture_output=True,
                                env=dict(env, ZIRAN_WEB_STOCK=str(empty)))
        assert result.returncode and str(empty).encode() in result.stderr, result.stderr
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        assert artifacts(output) == initial
    subprocess.run([*args, output / 'index'], env=dict(env, ZIRAN_WEB_STOCK=str(packs), PATH=''), check=True)
    assert {name for name, digest in artifacts(output).items() if digest != initial[name]} == {'index-web.zx'}
    subprocess.run(['node', BROWSER, output, '73'], check=True,
                   env=dict(env, CHROMIUM=env.get('CHROMIUM') or shutil.which('chromium')))
    print('PASS explicit packs override cached previews and preserve output on refusal', flush=True)


def previews(work, packs):
    check_cached_preview(work, packs)
    for view, wait in product([False, True], repeat=2):
        name = ('view' if view else 'console') + ('-async' if wait else '')
        source = work / f'{name}.tsx'
        text = ('async function run(){console.log(await Promise.resolve(42))} run();'
                if wait else 'console.log(42);')
        if view:
            text += 'export default <window title="example" w={200} h={200}><p>preview view</p></window>;'
        source.write_text(text + '\n')
        compare(work, packs, source, 'preview view' if view else '42', view=view, preview=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', nargs='?', type=Path)
    parser.add_argument('--preview', action='store_true')
    parser.add_argument('--documents', action='store_true')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='zx-stock-test-') as tmp:
        work = Path(tmp)
        packs = args.directory.resolve() if args.directory else work / 'packs'
        if not args.directory:
            command = ['node', '--experimental-transform-types', ROOT / 'tools/web/stock.ts', packs]
            if args.preview:
                command.append('--preview')
            if args.documents:
                command.append('--documents')
            subprocess.run(command, check=True)
        reject_source_tools(work, packs)
        document(work, packs, args.preview)
        if args.documents:
            return
        if args.preview:
            previews(work, packs)
            return
        for name, code in [('plain.lua', 'print(42)'), ('plainjs.ts', 'console.log(42)'),
                           ('waiting.ts', 'async function run(){console.log(await Promise.resolve(42))} run();')]:
            source = work / name
            source.write_text(code + '\n')
            compare(work, packs, source, '42')
        compare(work, packs, ROOT / 'examples/counter/main.tsx', 'count: 0', view=True)
        reject_damaged(work, packs)
        variants(work, packs)
        locales(work, packs)


if __name__ == '__main__':
    main()
