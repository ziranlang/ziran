#!/usr/bin/env python3
"""Verify the prepared SDK worker, its renamed imports and Wasm exports in Chromium."""
import argparse
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, artifacts


def check(work, packs):
    source = work / 'worker.ts'
    source.write_text("import { sha256 } from 'ziran/crypto/sha256';\nconsole.log(sha256('abc'));\n")
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    reference = work / 'reference'
    page = work / 'offline'
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    prepare = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs))
    subprocess.run([*args, reference / 'index'], env=prepare, check=True)
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    trace = work / 'trace'
    subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                    '-o', trace, *args, page / 'index'], env=offline, check=True)
    lines = trace.read_text().splitlines()
    assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
    assert artifacts(page) == artifacts(reference) and len(artifacts(page)) == 6
    subprocess.run(['node', BROWSER, page, hashlib.sha256(b'abc').hexdigest()], check=True)
    # Exercise the separate Worker context. Its module imports must resolve
    # against the output stem, including the worker's own engine instance.
    (page / 'index.html').write_text('''<script type="module">
const worker = new Worker('./index-native-derive-worker.js', {type: 'module'});
worker.onmessage = ({data}) => {
  worker.terminate();
  console.log(Array.from(data).join(','));
};
worker.onerror = () => console.error('Worker failed');
worker.postMessage({name: '_zx_crypto_pbkdf2_compute', password: Uint8Array.of(1,2),
  salt: Uint8Array.of(3,4), options: Uint32Array.of(2,32,0,0), length: 32});
</script>''')
    expected = hashlib.pbkdf2_hmac('sha256', bytes([1, 2]), bytes([3, 4]), 2, 32)
    subprocess.run(['node', BROWSER, page, ','.join(map(str, expected))], check=True)
    print('PASS offline provider worker, six identical artifacts and Chromium output')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('packs', type=Path, help='directory containing stock shells')
    with tempfile.TemporaryDirectory(prefix='zx-provider-worker-') as work:
        check(Path(work), parser.parse_args().packs.resolve())
