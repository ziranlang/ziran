#!/usr/bin/env python3
"""Exercise /app asset reads through native imports and a document service."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, ROOT, artifacts


def register_service(work, env):
    provider = work / 'reader'
    provider.mkdir()
    (provider / 'service.json').write_text(json.dumps({'web': {
        'sources': ['read.c'], 'adapter': 'adapter.js', 'register': 'register_reader'}}))
    (provider / 'adapter.js').write_text('addToLibrary({});\n')
    (provider / 'read.c').write_text('''#include "platform/web/service.h"
#include <stdio.h>
static ptrdiff_t read_file(void *state, ptrdiff_t size, const uint16_t **reply) {
  (void)state;
  (void)size;
  static uint16_t unit;
  FILE *file = fopen("/app/data/value.txt", "rb");
  if (!file) return -1;
  unit = fgetc(file);
  fclose(file);
  *reply = &unit;
  return 1;
}
void register_reader(ZxRuntime *runtime, void *host) {
  (void)runtime;
  (void)host;
  zx_web_register_service("reader", read_file, NULL, NULL);
}
''')
    source = work / 'main.ts'
    source.write_text('''import {service} from 'ziran';
const el = document.createElement('span');
el.textContent = service('reader')('read') ?? '';
console.log('read', el.textContent);
''')
    (work / 'ziran.toml').write_text('[app]\nsource = "main.ts"\n[services]\nreader = "reader"\n[dependencies]\n')
    subprocess.run([ROOT / 'ziran', 'update'], cwd=work, env=env, check=True)


def check(work, preview, linked, runtime=False):
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    if runtime:
        env['ZIRAN_WEB_DOCUMENT'] = 'runtime'
    if preview:
        env['ZIRAN_WEB_PREVIEW'] = '1'
    source = work / 'main.ts'
    if linked:
        source.write_text('''import 'ziran/host';
const f = native('host.fopen')('/app/data/value.txt', 'rb');
const el = document.createElement('span');
el.textContent = native('host.fread')(f, 1024);
native('host.fclose')(f);
console.log('read', el.textContent);
''')
    else:
        register_service(work, env)
    packs, assets, page = work / 'packs', work / 'assets', work / 'offline'
    (assets / 'data').mkdir(parents=True)
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    prepare = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs),
                   ZIRAN_WEB_PREPARE_ASSETS='1')
    subprocess.run([*args, work / 'prepare/index'], env=prepare, cwd=work, check=True)
    offline = dict(env, PATH='', ZIRAN_WEB_STOCK=str(packs), ZIRAN_WEB_ASSETS=str(assets))
    trace = work / 'trace'
    for value in ['A', 'B']:
        if runtime and value == 'B':
            source.write_text(source.read_text().replace("'read'", "'edited'"))
        (assets / 'data/value.txt').write_text(value)
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], cwd=work, env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        if value == 'A':
            initial = actual
        else:
            changed = {'index.js', 'index-assets.bin'}
            if runtime:
                changed.add('index-web.zx')
            assert {k for k in actual if actual[k] != initial[k]} == changed
        reference = work / 'reference'
        settings = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_ASSETS=str(assets))
        subprocess.run([*args, reference / 'index'], cwd=work, env=settings, check=True)
        assert actual['index-web.zx'] == artifacts(reference)['index-web.zx']
        label = 'edited' if runtime and value == 'B' else 'read'
        for folder in [page, reference]:
            subprocess.run(['node', BROWSER, folder, f'{label} {value}'], check=True)
    archive = page / 'index-assets.bin'
    archive.write_bytes(archive.read_bytes()[:-1])
    result = subprocess.run(['node', BROWSER, page, 'read B'], capture_output=True, text=True)
    assert result.returncode and 'ZX asset checksum mismatch' in result.stderr, result.stderr
    print('PASS document archive edit', 'import' if linked else 'service', 'preview' if preview else 'runtime' if runtime else 'fixed', flush=True)


if __name__ == '__main__':
    for preview, runtime in [(False, False), (True, False), (False, True)]:
        for linked in [True, False]:
            with tempfile.TemporaryDirectory(prefix='zx-document-files-') as folder:
                check(Path(folder), preview, linked, runtime)
