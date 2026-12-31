#!/usr/bin/env python3
"""Check which SDK the launcher uses and build offline outside any checkout."""
import argparse
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, ENV, ROOT, artifacts


def check(work, launcher, sdk, packs):
    compiler = sdk / 'build/ziran-compile'
    allowed = [launcher, sdk / 'ziran', compiler]
    if launcher == allowed[1]:
        allowed.pop(0)
    source = work / 'app.tsx'
    page = work / 'page'
    reference = work / 'reference'
    env = {'PATH': '', 'HOME': str(work), 'XDG_CACHE_HOME': str(work / 'cache')}
    if packs:
        env['ZIRAN_WEB_STOCK'] = str(packs)
    trace = work / 'trace'
    args = ['build', source, '--target', 'web', '-o']
    for label, text in [('42', 'console.log(42);'), ('73', 'console.log(73);'),
                        ('offline view', 'export default <window title="test" w={200} h={200}><p>offline view</p></window>;')]:
        source.write_text(text + '\n')
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-s', '4096', '-e',
                        'trace=execve,execveat,connect', '-o', trace, launcher, *args,
                        page / 'index'], cwd=work, env=env, check=True)
        lines = trace.read_text().splitlines()
        calls = [re.fullmatch(r'(\d+)\s+execve\("([^"]+)", .*\)\s+= 0', line) for line in lines]
        assert all(calls) and len({call[1] for call in calls}) == 1, lines[:5]
        assert [Path(call[2]) for call in calls] == allowed, lines[:5]
        # Compare to a direct source build from the verification checkout.
        settings = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
        subprocess.run([ROOT / 'build/ziran-compile', *args, reference / 'index'],
                       cwd=work, env=dict(settings, ZIRAN_WEB_ENGINE='build'), check=True)
        actual = artifacts(page)
        assert len(actual) == 5 and actual == artifacts(reference), actual
        subprocess.run(['node', BROWSER, page, label], check=True)
        print('PASS', label, 'one process, no connections, five identical files, Chromium', flush=True)
    print('Verified compiler', compiler, '(checkout)' if sdk == ROOT else '(separate SDK)')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sdk', type=Path, help='expected SDK root')
    parser.add_argument('--launcher', type=Path, help='installed wrapper, defaults to SDK launcher')
    parser.add_argument('--packs', type=Path, help='defaults to the SDK’s own build/web-stock')
    args = parser.parse_args()
    sdk = args.sdk.resolve()
    with tempfile.TemporaryDirectory(prefix='zx-web-launcher-') as folder:
        check(Path(folder), args.launcher.absolute() if args.launcher else sdk / 'ziran',
              sdk, args.packs.resolve() if args.packs else None)
