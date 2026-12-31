#!/usr/bin/env python3
"""Compare fixed document bundles and reusable browser previews with an empty PATH."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, artifacts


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
        if hosted:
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
        assert len(actual) == 3 and actual == artifacts(reference), actual
        subprocess.run(['node', BROWSER, page, label], check=True)
        if label == 'first page':
            initial = actual
        elif preview and label == 'edited tree':
            assert {k for k in actual if actual[k] != initial[k]} == {'index-web.zx'}
            subprocess.run(['node', BROWSER, work / 'initial', 'first page',
                            page / 'index-web.zx', 'edited tree'], check=True)
        elif preview and label == 'parser only':
            result = subprocess.run(['node', BROWSER, work / 'initial', 'first page',
                                     page / 'index-web.zx', label], capture_output=True, text=True)
            assert result.returncode and 'The browser host needs to be rebuilt' in result.stderr, result.stderr
        print('PASS', 'scroll' if hosted else 'plain', 'preview' if preview else 'fixed', label, 'three identical files, no child tools or connections', flush=True)


if __name__ == '__main__':
    for preview in [False, True]:
        with tempfile.TemporaryDirectory(prefix='zx-document-') as folder:
            check(Path(folder), preview)
            check(Path(folder), preview, hosted=True)
