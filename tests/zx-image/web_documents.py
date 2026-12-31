#!/usr/bin/env python3
"""Compare fixed document bundles and reusable browser previews with an empty PATH."""
import base64
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, ROOT, artifacts


def check(work, preview, hosted=False, runtime=False):
    packs = work / 'packs'
    source = work / 'page.ts'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    trace = work / 'trace'
    reference = work / 'reference'
    env = {key: value for key, value in ENV.items() if not key.startswith('ZIRAN_WEB_')}
    if runtime:
        env['ZIRAN_WEB_DOCUMENT'] = 'runtime'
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
        elif hosted == 'system':
            native = 'terminal' if label == 'first page' else 'scheduler'
            (work / 'system.c').write_text(f'''#include <zx.h>
static zx_value send(zx_value active) {{
  if (!zxv_as_number(active)) return zxv_number(17);
  return zxv_call1(zxv_native("host.{native}"), zxv_bytes_from("x", 1));
}}
static void zx_module_init(void) {{
  zxv_type_source("export declare const send: (active: number) => number;");
  zxv_export("send", zxv_callback(send));
}}
''')
            body = '''import 'ziran/host';
import {send} from './system.c';
if (send(0) !== 17) throw Error('system callback');
''' + body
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
        if label == 'edited tree' and not (preview or runtime):
            result = subprocess.run([*args, page / 'index'], env=offline, capture_output=True)
            assert result.returncode and artifacts(page) == initial, result.stderr
        page = work / ('initial' if label == 'first page' else 'changed')
        if (preview or runtime) and hosted and label == 'first page':
            # There is a plain document shell in the same pack directory.
            if preview and hosted == 'pinch':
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
        if label == 'first page' or not (preview or runtime):
            settings['ZIRAN_WEB_PREPARE_PROVIDER'] = str(packs)
        subprocess.run([*args, reference / 'index'], env=settings, check=True)
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        counts = {'system': 5, 'storage': 5, 'paint': 6, 'pinch': 5, 'clock': 5, 'avif': 6, 'avif-scroll': 6}
        expected = artifacts(reference)
        assert len(actual) == counts.get(hosted, 3) and actual == expected, (
            hosted, label, [k for k in actual.keys() | expected.keys() if actual.get(k) != expected.get(k)])
        subprocess.run(['node', BROWSER, page, label], check=True)
        if runtime:
            image = (page / 'index-web.zx').read_bytes()
            script = (page / 'index.js').read_bytes()
            integrity = b'sha256-' + base64.b64encode(hashlib.sha256(image).digest())
            assert script.count(integrity) == 1 and b'ziranHotReload' not in script
            if label == 'edited tree':
                assert {k for k in actual if actual[k] != initial[k]} == {'index-web.zx', 'index.js'}
                if not hosted:
                    (page / 'index-web.zx').write_bytes((work / 'initial/index-web.zx').read_bytes())
                    result = subprocess.run(['node', BROWSER, page, 'first page'], capture_output=True)
                    assert result.returncode and b'integrity' in result.stderr, result.stderr
                    (page / 'index-web.zx').write_bytes(image)
        if label == 'first page':
            initial = actual
            if hosted == 'system' and (runtime or preview):
                # A byte operation in another function still needs the C engine.
                system = work / 'system.c'
                original = system.read_text()
                system.write_text(original.replace('static void zx_module_init(void) {', '''static zx_value data(void) {
  return zxv_bytes_from("bytes", 5);
}
static void zx_module_init(void) {
  zxv_export("data", zxv_callback(data));'''))
                result = subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                                         '-o', trace, *args, page / 'index'], env=offline, capture_output=True)
                assert result.returncode and b'incompatible web SDK document' in result.stderr, result.stderr
                assert len(trace.read_text().splitlines()) == 1 and artifacts(page) == initial
                system.write_text(original)
            if runtime and not hosted:
                for invalid in [dict(ZIRAN_WEB_PREVIEW='1'), dict(ZIRAN_WEB_DOCUMENT='unknown'),
                                dict(ZIRAN_WEB_AOT='1'), dict(ZIRAN_WEB_RUNNER='1')]:
                    result = subprocess.run([*args, page / 'index'], env=offline | invalid, capture_output=True)
                    assert result.returncode and b'ZIRAN_WEB_DOCUMENT' in result.stderr, result.stderr
                    assert artifacts(page) == initial
                target = packs / 'runtime-document.pack'
                original = target.read_bytes()
                body = original[64:].replace(b'sha256-', b'sha000-')
                target.write_bytes(hashlib.sha256(body).hexdigest().encode() + body)
                result = subprocess.run([*args, page / 'index'], env=offline, capture_output=True)
                assert result.returncode and b'document integrity slot' in result.stderr, result.stderr
                assert artifacts(page) == initial
                target.write_bytes(original)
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
            if hosted in ('apps', 'system'):
                result = subprocess.run(command, capture_output=True, text=True)
                assert result.returncode and 'The browser host needs to be rebuilt' in result.stderr, result.stderr
            else:
                subprocess.run(command, check=True)
        elif preview and label == 'parser only':
            result = subprocess.run(['node', BROWSER, work / 'initial', 'first page',
                                     page / 'index-web.zx', label], capture_output=True, text=True)
            assert result.returncode and 'The browser host needs to be rebuilt' in result.stderr, result.stderr
        print('PASS', hosted or 'plain', 'preview' if preview else 'runtime' if runtime else 'fixed', label, len(actual), 'identical files, no child tools or connections', flush=True)


if __name__ == '__main__':
    for preview, runtime in [(False, False), (True, False), (False, True)]:
        with tempfile.TemporaryDirectory(prefix='zx-document-') as folder:
            for host in [False, 'pinch', 'clock', 'avif', 'avif-scroll', 'apps', 'scroll', 'storage', 'paint', 'system']:
                check(Path(folder), preview, host, runtime)
