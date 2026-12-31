#!/usr/bin/env python3
"""Compare a native provider reading staged files before and after offline edits."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, artifacts


def check(work, packs, language, preview):
    source = work / ('app.' + language)
    source.write_text("""local f = assert(io.open('/app/nested/asset.txt', 'rb'))
print(f:read('*a'))
f:close()
""" if language == 'lua' else """import 'ziran/host';
const f = native('host.fopen')('/app/nested/asset.txt', 'rb');
console.log(native('host.fread')(f, 1024));
native('host.fclose')(f);
""")
    data = work / 'data'
    (data / 'nested').mkdir(parents=True)
    (data / 'empty').mkdir()
    (data / 'zero').touch()
    (data / 'binary').write_bytes(bytes(range(256)))
    text = data / 'nested/asset.txt'
    text.write_text('first asset')
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    if preview:
        env['ZIRAN_WEB_PREVIEW'] = '1'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    reference = work / 'reference'
    page = work / 'offline'
    prepare = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs),
                   ZIRAN_WEB_PREPARE_ASSETS='1')
    subprocess.run([*args, work / 'prepare/index'], env=prepare, check=True)
    env['ZIRAN_WEB_ASSETS'] = str(data)
    subprocess.run([*args, reference / 'index'], env=dict(env, ZIRAN_WEB_ENGINE='build'), check=True)
    subprocess.run(['node', BROWSER, reference, text.read_text()], check=True)
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    trace = work / 'trace'

    def build():
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        return artifacts(page)

    initial = build()
    assert initial['index-web.zx'] == artifacts(reference)['index-web.zx']
    assert build() == initial
    subprocess.run(['node', BROWSER, page, text.read_text()], check=True)
    text.write_text('edited asset')
    edited = build()
    assert edited.keys() == initial.keys()
    assert {k for k in edited if edited[k] != initial[k]} == {'index-assets.bin', 'index.js'}
    subprocess.run(['node', BROWSER, page, text.read_text()], check=True)
    if preview:
        changed = work / 'changed.zx'
        original_source = source.read_text()
        source.write_text(original_source.replace("print(f:read('*a'))", "print('reloaded ' .. f:read('*a'))"))
        subprocess.run([COMPILER, 'build', source, '-o', changed], env=offline, check=True)
        subprocess.run(['node', BROWSER, page, text.read_text(), changed, 'reloaded edited asset'], check=True)
        update = build()
        assert {k for k in update if update[k] != edited[k]} == {'index-web.zx'}
        assert (page / 'index-web.zx').read_bytes() == changed.read_bytes()
        source.write_text(original_source)
        assert build() == edited
    elif language == 'lua':
        assert b'zxCompiled.zxImage' in (page / 'index.js').read_bytes()
        original_source = source.read_text()
        source.write_text(original_source + "print('different image')\n")
        failed = subprocess.run([*args, page / 'index'], env=offline, capture_output=True)
        assert failed.returncode and artifacts(page) == edited
        image = page / 'index-web.zx'
        original = image.read_bytes()
        image.write_bytes(original[:-1])
        failed = subprocess.run(['node', BROWSER, page, text.read_text()], capture_output=True)
        assert failed.returncode and b'Compiled ZX checksum mismatch' in failed.stderr, failed.stderr
        image.write_bytes(original)
        source.write_text(original_source)
    (data / 'link').symlink_to(text)
    failed = subprocess.run([*args, page / 'index'], env=offline, capture_output=True)
    assert failed.returncode and b'unsupported web asset type' in failed.stderr, failed.stderr
    assert artifacts(page) == edited
    (page / 'index-assets.bin').write_bytes(b'bad')
    failed = subprocess.run(['node', BROWSER, page, text.read_text()], capture_output=True)
    assert failed.returncode and b'ZX asset checksum mismatch' in failed.stderr, failed.stderr
    print('PASS native provider assets, offline edits, deterministic output, symlink and checksum rejection')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('packs', type=Path, help='directory containing --assets stock shells')
    parser.add_argument('--preview', action='store_true')
    args = parser.parse_args()
    for language in (['lua'] if args.preview else ['ts', 'lua']):
        with tempfile.TemporaryDirectory(prefix='zx-assets-') as work:
            check(Path(work), args.packs.resolve(), language, args.preview)
