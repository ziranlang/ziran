#!/usr/bin/env python3
"""Check freestanding C services with no compiler or network at consumption."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, ROOT, artifacts


def check(work):
    provider = work / 'provider'
    provider.mkdir()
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
    (work / 'ziran.toml').write_text('[app]\nsource = "main.ts"\n[services]\nprobe = "provider"\nalias = "provider"\n[dependencies]\n')
    source = work / 'main.ts'
    packs, page, reference = work / 'packs', work / 'offline', work / 'reference'
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    offline = dict(env, PATH='', ZIRAN_WEB_STOCK=str(packs))
    trace = work / 'trace'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    for label, value in [('first', 'A'), ('edited', 'A'), ('rebuilt', 'B')]:
        source.write_text(f'''import {{service}} from 'ziran';
const probe = service('probe');
console.log('{label}', probe('x'), service('alias')('x'));
''')
        settings = dict(env, ZIRAN_WEB_ENGINE='build')
        if label == 'first':
            subprocess.run([ROOT / 'ziran', 'update'], cwd=work, env=env, check=True)
        if label != 'edited':
            settings['ZIRAN_WEB_PREPARE_PROVIDER'] = str(packs)
        subprocess.run([*args, reference / 'index'], cwd=work, env=settings, check=True)
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], cwd=work, env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        assert len(actual) == 7 and actual == artifacts(reference), actual
        assert actual['index-service-probe.wasm'] == actual['index-service-alias.wasm']
        for folder in [reference, page]:
            subprocess.run(['node', BROWSER, folder, f'{label} {value} {value}'], check=True)
        print('PASS', label, value, 'seven identical artifacts and offline C service', flush=True)
        if label == 'edited':
            header.write_text("#define VALUE 'B'\n")
            result = subprocess.run([*args, page / 'index'], cwd=work, env=offline, capture_output=True)
            assert result.returncode and b'stale web SDK input' in result.stderr and b'value.h' in result.stderr, result.stderr
            assert artifacts(page) == actual


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='zx-web-c-') as folder:
        check(Path(folder))
