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
    if port == 'avif':
        source.write_text(f"""import {{ decode }} from 'ziran/avif/avif';
import image from '{os.path.relpath(fixture, work)}';
const result = decode(image);
console.log('decoded', result?.width, result?.height);
""")
        expected = 'decoded 148 148'
    else:
        source.write_text('''import { service } from 'ziran';
const paint = service('paint');
const page = JSON.parse(paint('{"op":"open","scene":30,"tall":true}') ?? '{}');
console.log('paint', page.width, page.height);
''')
        expected = 'paint 720 960'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    page = work / 'offline'
    reference = work / 'reference'
    trace = work / 'trace'
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    # Independently fit the raw engine with the SDK reader before native publication.
    marker = work / 'expected.wasm'
    prepare = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs),
                   NODE_OPTIONS='--import=' + (ROOT / 'tests/zx-image/web_inputs.ts').as_uri(),
                   ZX_CHECK_INPUTS=str(marker))
    subprocess.run([*args, reference / 'index'], env=prepare, check=True)
    assert marker.read_bytes() == (reference / 'index.wasm').read_bytes()
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                    '-o', trace, *args, page / 'index'], env=offline, check=True)
    lines = trace.read_text().splitlines()
    assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
    actual = artifacts(page)
    assert actual == artifacts(reference) and len(actual) == 6, list(actual)
    notice = (page / f'index-native-{port}-licenses.txt').read_bytes().lower()
    assert port.encode() in notice and b'copyright' in notice
    subprocess.run(['node', BROWSER, page, expected], check=True)
    print('PASS', port, expected, 'identical artifacts including licenses', flush=True)


if __name__ == '__main__':
    for port in ['avif', 'cairo']:
        with tempfile.TemporaryDirectory(prefix='zx-port-') as work:
            check(Path(work), Path(sys.argv[1]).resolve(), port)
