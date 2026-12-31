#!/usr/bin/env python3
"""A service declared unavailable on web stays absent until its manifest changes."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, ROOT, artifacts


def check(work, document, preview):
    source = work / 'main.ts'
    manifest = work / 'device/service.json'
    manifest.parent.mkdir()
    manifest.write_text('{"web":null}\n')
    (work / 'ziran.toml').write_text('[app]\nsource = "main.ts"\n[services]\ndevice = "device"\n[dependencies]\n')
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    if preview:
        env['ZIRAN_WEB_PREVIEW'] = '1'
    subprocess.run([ROOT / 'ziran', 'update'], cwd=work, env=env, check=True)
    packs, page, reference, trace = work / 'packs', work / 'offline', work / 'source', work / 'trace'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    offline = dict(env, PATH='', HOME=str(work), XDG_CACHE_HOME=str(work / 'cache'), ZIRAN_WEB_STOCK=str(packs))

    def build():
        result = subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                                 '-o', trace, *args, page / 'index'], cwd=work, env=offline, capture_output=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        return result

    for version in ['first', 'edited']:
        program = "import {service} from 'ziran';\nconst reply = service('device')('ping') ?? 'absent';\n"
        if document:
            program += "const el = document.createElement('span'); el.textContent = reply;\n"
        value = 'el.textContent' if document else 'reply'
        source.write_text(program + f"console.log('{version}', {value});\n")
        settings = dict(env, ZIRAN_WEB_ENGINE='build')
        if version == 'first' or (document and not preview):
            settings['ZIRAN_WEB_PREPARE_PROVIDER'] = str(packs)
        subprocess.run([*args, reference / 'index'], cwd=work, env=settings, check=True)
        result = build()
        assert not result.returncode, result.stderr
        actual = artifacts(page)
        assert len(actual) == (3 if document else 5) and actual == artifacts(reference), actual
        subprocess.run(['node', BROWSER, page, version + ' absent'], check=True)
    manifest.write_text('{"web":"device.ts"}\n')
    result = build()
    assert result.returncode and b'stale web SDK input' in result.stderr, result.stderr
    assert artifacts(page) == actual
    print('PASS unbound service and manifest change', 'DOM' if document else 'console',
          'preview' if preview else 'fixed', flush=True)


if __name__ == '__main__':
    for document in [True, False]:
        for preview in [False, True]:
            with tempfile.TemporaryDirectory(prefix='zx-web-unbound-') as folder:
                check(Path(folder), document, preview)
