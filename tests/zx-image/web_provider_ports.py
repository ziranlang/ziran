#!/usr/bin/env python3
"""Offline web builds retain the native port code and its license notices."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from web_stock import BROWSER, COMPILER, ENV, ROOT, artifacts


def check(work, packs, port):
    fixture = ROOT / 'examples/module-libraries/fixtures/qr.avif'
    source = work / 'app.ts'
    if port == 'libpng':
        source = ROOT / 'tests/zx-image/view-three/main.tsx'
    elif port == 'openssl':
        source = ROOT / 'examples/module-libraries/entries/ed25519_keys/main.ts'
        expected = 'PASS ed25519/keys'
    elif port == 'theora':
        source = work / 'movie.lua'
        source.write_text('''local video = love.graphics.newVideo('colors.ogv', {audio=false})
assert(video:getWidth() == 48 and video:getHeight() == 32)
video:seek(1)
assert(video:tell() == 1)
print('decoded Theora 48x32')
''')
        expected = 'decoded Theora 48x32'
    elif port == 'avif':
        source.write_text(f"""import {{ decode }} from 'ziran/avif/avif';
import image from '{os.path.relpath(fixture, work)}';
const result = decode(image);
console.log('decoded', result?.width, result?.height);
""")
        expected = 'decoded 148 148'
    elif port == 'cairo':
        source.write_text('''import { service } from 'ziran';
const paint = service('paint');
const page = JSON.parse(paint('{"op":"open","scene":30,"tall":true}') ?? '{}');
console.log('paint', page.width, page.height);
''')
        expected = 'paint 720 960'
    else:
        raise ValueError(port)
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    page = work / 'offline'
    reference = work / 'reference'
    trace = work / 'trace'
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    # Independently fit the raw engine with the SDK reader before native publication.
    marker = work / 'expected.wasm'
    prepare = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs))
    if port == 'theora':
        prepare['ZIRAN_WEB_PREPARE_ASSETS'] = '1'
        env['ZIRAN_WEB_ASSETS'] = str(ROOT / 'tests/coverage/love/assets')
    else:
        prepare.update(NODE_OPTIONS='--import=' + (ROOT / 'tests/zx-image/web_inputs.ts').as_uri(),
                       ZX_CHECK_INPUTS=str(marker))
    subprocess.run([*args, reference / 'index'], env=prepare, check=True)
    if port != 'theora':
        assert marker.read_bytes() == (reference / 'index.wasm').read_bytes()
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                    '-o', trace, *args, page / 'index'], env=offline, check=True)
    lines = trace.read_text().splitlines()
    assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
    actual = artifacts(page)
    if port == 'theora':
        # The source toolchain preloads the fonts and movie in a single data file.
        # The SDK engine embeds the fonts and stages the application files separately.
        assert len(actual) == 8 and 'index-assets.bin' in actual, list(actual)
        # Asyncify providers have no paired-link metadata and must remain whole.
        assert actual['index.wasm'] == artifacts(reference)['index.wasm']
        assert actual['index-native-derive-worker.js'] == artifacts(reference)['index-native-derive-worker.js']
        assert actual['index-web.zx'] == artifacts(reference)['index-web.zx']
        subprocess.run([*args, reference / 'index'], env=dict(env, ZIRAN_WEB_ENGINE='build'), check=True)
        assert actual['index-web.zx'] == artifacts(reference)['index-web.zx']
    else:
        assert actual == artifacts(reference), list(actual)
        assert len(actual) == (5 if port in ('openssl', 'libpng') else 6), list(actual)
    if port == 'libpng':
        subprocess.run(['node', ROOT / 'tests/zx-image/view_three.mjs', page], check=True)
        print('PASS libpng source and offline texture artifacts match', flush=True)
        return
    if port != 'openssl':
        name = f'index-native-{port}-licenses.txt'
        assert actual[name] == artifacts(reference)[name]
        notice = (page / name).read_bytes().lower()
        assert b'copyright' in notice and (b'xiph.org' if port == 'theora' else port.encode()) in notice
    subprocess.run(['node', BROWSER, reference, expected], check=True)
    subprocess.run(['node', BROWSER, page, expected], check=True)
    if port == 'theora':
        image = page / 'index-web.zx'
        image.write_bytes(image.read_bytes()[:-1])
        damaged = subprocess.run(['node', BROWSER, page], capture_output=True, text=True)
        assert damaged.returncode and 'Compiled ZX checksum mismatch' in damaged.stderr, damaged.stderr
    print('PASS', port, expected, 'source and offline browser parity', flush=True)


if __name__ == '__main__':
    for port in sys.argv[2:] or ['avif', 'cairo', 'openssl', 'theora', 'libpng']:
        with tempfile.TemporaryDirectory(prefix='zx-port-') as work:
            check(Path(work), Path(sys.argv[1]).resolve(), port)
