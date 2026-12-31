#!/usr/bin/env python3
"""Check mixed browser and freestanding C services with no compiler or network at consumption."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, ROOT, artifacts


def section(module, wanted):
    offset = 8
    while offset < len(module):
        kind = module[offset]
        offset += 1
        size = 0
        for shift in range(0, 35, 7):
            byte = module[offset]
            offset += 1
            size |= (byte & 127) << shift
            if byte < 128:
                break
        if kind == wanted:
            return offset, offset + size
        offset += size
    raise AssertionError(f'missing Wasm section {wanted}')


def check(work, preview, document=False):
    work = work / 'project'
    work.mkdir()
    provider = work / 'provider'
    provider.mkdir()
    adapter = work / 'adapter'
    adapter.mkdir()
    (adapter / 'service.json').write_text(json.dumps({'web': 'web.ts'}))
    (adapter / 'web.ts').write_text("import {tag} from './tag.ts'; export function prepare(){return {call(input:string){return tag + input}}}")
    imported = adapter / 'tag.ts'
    imported.write_text("export const tag = 'one';")
    manifest = provider / 'service.json'
    manifest.write_text(json.dumps({'c': {'abi': 1, 'entry': 'run', 'sources': ['run.c']}}))
    (provider / 'run.c').write_text('''#include <stdint.h>
#include "value.h"
int32_t run(const char *input, uint32_t n, char *reply, uint32_t size) {
    if (!n || !size || input[0] != 'x') return -1;
    reply[0] = VALUE;
    return 1;
}
''')
    header = provider / 'value.h'
    header.write_text("#define VALUE 'A'\n")
    (work / 'ziran.toml').write_text('[app]\nsource = "main.ts"\n[services]\nprobe = "provider"\nalias = "provider"\ntag = "adapter"\n[dependencies]\n')
    source = work / 'main.ts'
    packs, page, reference = work / 'packs', work / 'offline', work / 'reference'
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    if preview:
        env['ZIRAN_WEB_PREVIEW'] = '1'
    offline = dict(env, PATH='', ZIRAN_WEB_STOCK=str(packs))
    trace = work / 'trace'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    for label, value in [('first', 'A'), ('edited', 'A'), ('rebuilt', 'B')]:
        value_source = "const value = service('probe')('x');"
        if document:
            value_source += """
const el = document.createElement('span');
el.textContent = value ?? '';
"""
        source.write_text(f'''import {{service}} from 'ziran';
{value_source}
console.log('{label}', {'el.textContent' if document else 'value'}, service('alias')('x'), service('tag')('!'));
''')
        settings = dict(env, ZIRAN_WEB_ENGINE='build')
        if label == 'first':
            subprocess.run([ROOT / 'ziran', 'update'], cwd=work, env=env, check=True)
        if label != 'edited' or (document and not preview):
            settings['ZIRAN_WEB_PREPARE_PROVIDER'] = str(packs)
        subprocess.run([*args, reference / 'index'], cwd=work, env=settings, check=True)
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], cwd=work, env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        assert len(actual) == (5 if document else 7) and actual == artifacts(reference), actual
        assert actual['index-service-probe.wasm'] == actual['index-service-alias.wasm']
        if label == 'first':
            moved = work.rename(work.parent / 'relocated"project')
            subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                            '-o', moved / 'trace', COMPILER, 'build', 'main.ts', '--target', 'web',
                            '-o', 'moved/index'], cwd=moved, check=True,
                           env=dict(offline, ZIRAN_WEB_STOCK=str(moved / 'packs')))
            moved.rename(work)
            lines = trace.read_text().splitlines()
            assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
            assert artifacts(work / 'moved') == actual
            print('PASS relocated project and offline packs', flush=True)
        if preview and label == 'first':
            initial = actual
            page = work / 'changed'
            continue
        if preview and label == 'edited':
            assert {k for k in actual if initial[k] != actual[k]} == {'index-web.zx'}
            subprocess.run(['node', BROWSER, work / 'offline', 'first A A one!',
                            page / 'index-web.zx', 'edited A A one!'], check=True)
            print('PASS live preview replacement with both service names', flush=True)
        tag = "two" if label == "rebuilt" else "one"
        for folder in [reference, page]:
            subprocess.run(['node', BROWSER, folder, f'{label} {value} {value} {tag}!'], check=True)
        print('PASS', label, value, len(actual), 'identical artifacts and offline C service', flush=True)
        if label == 'edited':
            # With a valid outer digest, the driver must still check the module
            # header and resolve names against the selected service directories.
            pattern = f"document-{actual['index-web.zx']}-*.pack" if document and not preview else '*.pack'
            target, = packs.glob(pattern)
            body = target.read_bytes()[64:]
            # Swap just the function names. Both are valid Wasm function
            # exports, but the call and the accessor take different arguments.
            module = (page / 'index-service-probe.wasm').read_bytes()
            call, reply = b'\x09zx_c_call', b'\x0azx_c_reply'
            swapped = module.replace(call, b'@swap@', 1).replace(reply, call, 1).replace(b'@swap@', reply, 1)
            subprocess.run(['node', '-e', "new WebAssembly.Module(require('fs').readFileSync(0))"],
                           input=swapped, check=True)
            # The bridge has two 1 MiB static buffers. A smaller memory can
            # validate as Wasm but cannot satisfy that contract.
            start, end = section(module, 5)
            assert module[start:end - 1] == b'\x01\x00'
            memory = end - 1
            assert 32 <= module[memory] < 128
            small = module[:memory] + b'\x01' + module[memory + 1:]
            subprocess.run(['node', '-e', "new WebAssembly.Module(require('fs').readFileSync(0))"],
                           input=small, check=True)
            _, end = section(module, 10)
            assert module[end - 1] == 0x0b
            broken = module[:end - 1] + b'\x01' + module[end:]
            for old, new, reason in [(b'\0asm', b'xxxx', b'invalid web SDK C service module'),
                                     (module, broken, b'invalid web SDK C service module'),
                                     (module, small, b'invalid web SDK C service module'),
                                     (module, swapped, b'invalid web SDK C service module'),
                                     (b'zx_c_capacity', b'zx_c_capacitX', b'invalid web SDK C service module'),
                                     (b'@provider/tag/', b'@provider/bad/', b'web service path'),
                                     (b'@c-service/alias/', b'@c-service/other/', b'C service path')]:
                bad = body.replace(old, new, 1)
                assert bad != body
                target.write_bytes(hashlib.sha256(bad).hexdigest().encode() + bad)
                result = subprocess.run([*args, page / 'index'], cwd=work, env=offline, capture_output=True)
                assert result.returncode and reason in result.stderr, result.stderr
                assert artifacts(page) == actual
            target.write_bytes(hashlib.sha256(body).hexdigest().encode() + body)
            imported.write_text("export const tag = 'two';")
            result = subprocess.run([*args, page / 'index'], cwd=work, env=offline, capture_output=True)
            assert result.returncode and b'stale web SDK input' in result.stderr and b'tag.ts' in result.stderr, result.stderr
            assert artifacts(page) == actual
            imported.write_text("export const tag = 'one';")
            header.write_text("#define VALUE 'B'\n")
            result = subprocess.run([*args, page / 'index'], cwd=work, env=offline, capture_output=True)
            assert result.returncode and b'stale web SDK input' in result.stderr and b'value.h' in result.stderr, result.stderr
            assert artifacts(page) == actual
            imported.write_text("export const tag = 'two';")


if __name__ == '__main__':
    for preview in [False, True]:
        with tempfile.TemporaryDirectory(prefix='zx-web-c-') as folder:
            check(Path(folder), preview)
        with tempfile.TemporaryDirectory(prefix='zx-document-c-') as folder:
            check(Path(folder), preview, document=True)
