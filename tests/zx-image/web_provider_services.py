#!/usr/bin/env python3
"""Compare service providers and hosted browser adapters before and after edits."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, artifacts


def check(work, hosted):
    packs = work / 'packs'
    source = work / 'app.ts'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    reference = work / 'reference'
    page = work / 'offline'
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    trace = work / 'trace'
    program = '''import { service } from 'ziran';
const storage = service('storage');
const ready = JSON.parse(storage('{"op":"ready"}') ?? '{}').ok;
'''
    if hosted:
        program += '''const scroll = service('scroll');
const result = scroll('["absent",1]');
'''
    for version in ['first', 'edited']:
        label = f'{version} ' + ('hosted' if hosted else 'native')
        source.write_text(program + f'console.log("{label}", ready' + (', result' if hosted else '') + ');\n')
        settings = dict(env, ZIRAN_WEB_ENGINE='build')
        if version == 'first':
            settings['ZIRAN_WEB_PREPARE_PROVIDER'] = str(packs)
        subprocess.run([*args, reference / 'index'], env=settings, check=True)
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        assert actual == artifacts(reference) and len(actual) == 5
        expected = label + ' true' + (' false' if hosted else '')
        subprocess.run(['node', BROWSER, page, expected], check=True)
        print('PASS', expected, 'five identical artifacts with no child tools or connections', flush=True)
    # A different service selection cannot reuse the old registration table.
    source.write_text(program.replace("service('storage')", "service('namespace')"))
    result = subprocess.run([*args, page / 'index'], env=offline, capture_output=True)
    assert result.returncode and artifacts(page) == actual


if __name__ == '__main__':
    for hosted in [False, True]:
        with tempfile.TemporaryDirectory(prefix='zx-services-') as work:
            check(Path(work), hosted)
