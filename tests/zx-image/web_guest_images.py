#!/usr/bin/env python3
"""Check that guest images and window adapters retain the full browser runtime offline."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, artifacts


def embedded(work, version, env):
    guest = work / 'guest.tsx'
    guest.write_text(f"""export function hostedView(){{return <p>guest</p>;}}
export function hostedCommand(request:string){{return request.toUpperCase() + ' {version}';}}
""")
    image = work / 'guest.zx'
    subprocess.run([COMPILER, 'build', guest, '--target', 'zx', '-o', image], env=env, check=True)
    image.replace(work / 'guest.zx.bin')
    return """import {valueService} from 'ziran';
import image from './guest.zx.bin';
const host = valueService('embedded-app');
interface Guest { command: (request:string) => string | undefined; close: () => void; }
const app = host({image, broker: (name:string, request:string) => undefined}) as Guest | undefined;
if (!app) throw Error('missing guest');
const state = app.command('guest');
app.close();
"""


def check(work, preview, view, mounted=False, guest=False, window=False):
    source = work / ('app.tsx' if view else 'app.ts')
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    reference, page, packs = work / 'reference', work / 'offline', work / 'packs'
    env = {key: value for key, value in ENV.items() if not key.startswith('ZIRAN_WEB_')}
    if preview:
        env['ZIRAN_WEB_PREVIEW'] = '1'
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    trace = work / 'trace'
    for version in ['first', 'edited']:
        program = '''import {service} from 'ziran';
const reply = service('apps')('{"mode":"start","id":"absent","api":1,"contract":"example","version":1,"request":"api"}');
const state = JSON.parse(reply ?? '{}').state;
'''
        label = version
        if guest:
            program = embedded(work, version, env)
            label = 'reply'
        if window:
            program = """import {valueService} from 'ziran';
const host = valueService('host');
const state = host(['gamepadPlatform', 0, 0, '']) as string;
"""
        if mounted:
            program += "export function ExampleService(request:string){return request;}\n"
        source.write_text(program + (f'export default <window title="guest" w={{240}} h={{200}}><p>{label} {{state}}</p></window>;\n'
                                     if view else f'console.log("{label}", state);\n'))
        settings = dict(env, ZIRAN_WEB_ENGINE='build')
        if version == 'first':
            settings['ZIRAN_WEB_PREPARE_PROVIDER'] = str(packs)
        subprocess.run([*args, reference / 'index'], env=settings, check=True)
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        assert len(actual) == 5 and actual == artifacts(reference), actual
        expected = 'reply GUEST ' + version if guest else version + ' unavailable'
        if window:
            expected = version + ' Web'
        subprocess.run(['node', BROWSER, page, expected], check=True)
        if version == 'first':
            initial = actual
        else:
            assert {k for k in actual if actual[k] != initial[k]} == {'index-web.zx'}
        print('PASS', expected, 'mounted' if mounted else source.suffix,
              'preview' if preview else 'fixed', flush=True)


if __name__ == '__main__':
    for preview in [False, True]:
        for view in [False, True]:
            with tempfile.TemporaryDirectory(prefix='zx-window-host-') as folder:
                check(Path(folder), preview, view, window=True)
        with tempfile.TemporaryDirectory(prefix='zx-embedded-') as folder:
            check(Path(folder), preview, True, guest=True)
        for view, mounted in [(False, False), (True, False), (True, True)]:
            with tempfile.TemporaryDirectory(prefix='zx-guest-') as folder:
                check(Path(folder), preview, view, mounted)
