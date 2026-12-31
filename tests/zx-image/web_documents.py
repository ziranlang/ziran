#!/usr/bin/env python3
"""Compare fixed document bundles and reusable browser previews with an empty PATH."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, ROOT, artifacts


def check(work, preview, hosted=False):
    packs = work / 'packs'
    source = work / 'page.ts'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    trace = work / 'trace'
    reference = work / 'reference'
    env = {key: value for key, value in ENV.items() if not key.startswith('ZIRAN_WEB_')}
    if preview:
        env['ZIRAN_WEB_PREVIEW'] = '1'
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    for label, body in [('first page', '''const list = document.createElement('ul');
const item = document.createElement('li');
item.append(document.createTextNode('first page'));
list.append(item);
console.log(list.lastElementChild!.textContent);'''),
                        ('edited tree', '''const doc = new DOMParser().parseFromString('<tree/>', 'text/xml');
const item = document.createElement('li');
item.textContent = doc.documentElement.tagName;
console.log('edited', item.textContent);'''),
                        ('parser only', '''console.log(Document.parseHTMLUnsafe('<p>parser only</p>').body.textContent);''')]:
        if hosted in ('avif', 'avif-scroll'):
            image = ROOT / 'examples/module-libraries/fixtures/qr.avif'
            body = f"""import {{decode}} from 'ziran/avif/avif';
import image from '{os.path.relpath(image, work)}';
const result = decode(image);
if (result?.width !== 148 || result?.height !== 148) throw Error('decode');
""" + body
        elif hosted == 'clock':
            body = '''import {monotonicMilliseconds} from 'ziran/time/clock';
if (!(monotonicMilliseconds() >= 0)) throw Error('clock');
''' + body
        elif hosted == 'pinch':
            body = "const handlers = {onPinch: () => 42}; if (handlers.onPinch() !== 42) throw Error('gesture');\n" + body
        elif hosted == 'apps':
            body = '''import {service} from 'ziran';
const reply = service('apps')('{"mode":"start","id":"absent","api":1,"contract":"example","version":1,"request":"api"}');
if (JSON.parse(reply ?? '{}').state !== 'unavailable') throw Error('apps did not run');
''' + body
        elif hosted == 'paint':
            body = '''import {service} from 'ziran';
const page = JSON.parse(service('paint')('{"op":"open","scene":30,"tall":true}') ?? '{}');
if (page.width !== 720 || page.height !== 960) throw Error('paint did not run');
''' + body
        elif hosted == 'storage':
            body = '''import {service} from 'ziran';
if (!JSON.parse(service('storage')('{"op":"ready"}') ?? '{}').ok) throw Error('storage did not run');
''' + body
        if hosted in ('scroll', 'avif-scroll'):
            body = '''import {service} from 'ziran';
if (service('scroll')('["absent",1]') !== 'false') throw Error('scroll did not run');
''' + body
        source.write_text(body + '\n')
        if label == 'edited tree' and not preview:
            result = subprocess.run([*args, page / 'index'], env=offline, capture_output=True)
            assert result.returncode and artifacts(page) == initial, result.stderr
        page = work / ('initial' if label == 'first page' else 'changed')
        if preview and hosted and label == 'first page':
            # There is a plain document shell in the same pack directory.
            if hosted == 'pinch':
                # An edit adding the gesture host must request a page reload
                # before disposing the plain preview or running the new image.
                edit = work / 'pinch.zx'
                subprocess.run([COMPILER, 'build', source, '-o', edit], env=offline, check=True)
                result = subprocess.run(['node', BROWSER, page, 'first page', edit, label],
                                        capture_output=True, text=True)
                assert result.returncode and 'The browser host needs to be rebuilt' in result.stderr, result.stderr
            previous = artifacts(page)
            result = subprocess.run([*args, page / 'index'], env=offline, capture_output=True)
            assert result.returncode and artifacts(page) == previous, result.stderr
        settings = dict(env, ZIRAN_WEB_ENGINE='build')
        if label == 'first page' or not preview:
            settings['ZIRAN_WEB_PREPARE_PROVIDER'] = str(packs)
        subprocess.run([*args, reference / 'index'], env=settings, check=True)
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        counts = {'storage': 5, 'paint': 6, 'pinch': 5, 'clock': 5, 'avif': 6, 'avif-scroll': 6}
        assert len(actual) == counts.get(hosted, 3) and actual == artifacts(reference), actual
        subprocess.run(['node', BROWSER, page, label], check=True)
        if label == 'first page':
            initial = actual
            if hosted in ('avif', 'avif-scroll'):
                assert (page / 'index-native-avif-licenses.txt').stat().st_size
            if hosted == 'paint':
                notice = (page / 'index-native-cairo-licenses.txt').read_bytes()
                assert notice
                target, = [f for f in packs.glob('*.pack') if f.read_bytes().endswith(notice)]
                original = target.read_bytes()
                body = original[64:].replace(b'native-cairo-licenses.txt', b'native-other-licenses.txt')
                target.write_bytes(hashlib.sha256(body).hexdigest().encode() + body)
                result = subprocess.run([*args, page / 'index'], env=offline, capture_output=True)
                assert result.returncode and b'invalid web SDK provider license' in result.stderr, result.stderr
                assert artifacts(page) == initial
                target.write_bytes(original)
            if hosted == 'storage':
                wasm = (page / 'index.wasm').read_bytes()
                target, = [f for f in packs.glob('*.pack') if f.read_bytes().endswith(wasm)]
                original = target.read_bytes()
                body = original[64:-len(wasm)] + b'xxxx' + wasm[4:]
                target.write_bytes(hashlib.sha256(body).hexdigest().encode() + body)
                result = subprocess.run([*args, page / 'index'], env=offline, capture_output=True)
                assert result.returncode and b'invalid web SDK document service' in result.stderr, result.stderr
                assert artifacts(page) == initial
                target.write_bytes(original)
        elif preview and label == 'edited tree':
            assert {k for k in actual if actual[k] != initial[k]} == {'index-web.zx'}
            command = ['node', BROWSER, work / 'initial', 'first page', page / 'index-web.zx', 'edited tree']
            if hosted == 'apps':
                result = subprocess.run(command, capture_output=True, text=True)
                assert result.returncode and 'The browser host needs to be rebuilt' in result.stderr, result.stderr
            else:
                subprocess.run(command, check=True)
        elif preview and label == 'parser only':
            result = subprocess.run(['node', BROWSER, work / 'initial', 'first page',
                                     page / 'index-web.zx', label], capture_output=True, text=True)
            assert result.returncode and 'The browser host needs to be rebuilt' in result.stderr, result.stderr
        print('PASS', hosted or 'plain', 'preview' if preview else 'fixed', label, len(actual), 'identical files, no child tools or connections', flush=True)


if __name__ == '__main__':
    for preview in [False, True]:
        with tempfile.TemporaryDirectory(prefix='zx-document-') as folder:
            check(Path(folder), preview)
            check(Path(folder), preview, hosted='pinch')
            check(Path(folder), preview, hosted='clock')
            check(Path(folder), preview, hosted='avif')
            check(Path(folder), preview, hosted='avif-scroll')
            check(Path(folder), preview, hosted='apps')
            check(Path(folder), preview, hosted='scroll')
            check(Path(folder), preview, hosted='storage')
            check(Path(folder), preview, hosted='paint')
