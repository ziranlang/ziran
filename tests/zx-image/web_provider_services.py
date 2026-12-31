#!/usr/bin/env python3
"""Compare service providers and hosted browser adapters before and after edits."""
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, artifacts


def missing_pack(args, page, offline, trace, actual):
    # A normal PATH makes a mistaken invocation of Node visible even if it succeeds.
    settings = dict(offline, PATH=ENV['PATH'])
    result = subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                             '-o', trace, *args, page / 'index'], env=settings, capture_output=True)
    lines = trace.read_text().splitlines()
    assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
    assert result.returncode and b'missing web SDK pack:' in result.stderr, result.stderr
    assert artifacts(page) == actual


def check(work, hosted, view=False, preview=False, mounted=False):
    packs = work / 'packs'
    source = work / ('app.tsx' if view else 'app.ts')
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    reference = work / 'reference'
    page = work / 'offline'
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    if preview:
        env['ZIRAN_WEB_PREVIEW'] = '1'
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    trace = work / 'trace'
    program = '''import { service } from 'ziran';
const storage = service('storage');
const ready = JSON.parse(storage('{"op":"ready"}') ?? '{}').ok;
'''
    if view:
        program = """import { service } from 'ziran';
const theme = service('theme');
const name = JSON.parse(theme('{"op":"read"}') ?? '{}').theme.source;
"""
    elif hosted:
        program += '''const scroll = service('scroll');
const result = scroll('["absent",1]');
'''
    for version in ['first', 'edited']:
        label = f'{version} ' + ('hosted' if hosted else 'native')
        if view:
            callback = 'GreetingService' if mounted else version + 'Greeting'
            if mounted and not hosted:
                program = "const name = 'local';\n"
            source.write_text(program + f"""export function {callback}(request:string){{return request === 'api' ? '{{\"id\":\"greeting\",\"api\":1}}' : '{version}';}}
export default <window title="example" w={{240}} h={{200}}><p>{version} theme {{name}}</p></window>;
""")
        else:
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
        wanted = artifacts(reference)
        assert len(actual) == 5
        if mounted:
            assert actual == wanted, [k for k in actual if actual[k] != wanted.get(k)]
            expected = version + ' theme ' + ('browser' if hosted else 'local')
            subprocess.run(['node', BROWSER, page, expected], check=True)
            if preview and version == 'first':
                first, initial = expected, actual
                page = work / 'changed'
            elif preview:
                assert {k for k in actual if actual[k] != initial[k]} == {'index-web.zx'}
                # Live bindings belong to the mounted page until it closes.
                result = subprocess.run(['node', BROWSER, work / 'offline', first,
                                         page / 'index-web.zx', expected], capture_output=True, text=True)
                assert result.returncode and 'The browser host needs to be rebuilt' in result.stderr, result.stderr
            print('PASS', expected, 'mounted view with identical artifacts', flush=True)
            continue
        if preview:
            assert actual == wanted, [k for k in actual if actual[k] != wanted.get(k)]
            expected = version + ' theme browser' if view else label + ' true' + (' false' if hosted else '')
            if version == 'first':
                initial = actual
                first = expected
                page = work / 'changed'
            else:
                assert {k for k in actual if actual[k] != initial[k]} == {'index-web.zx'}
                subprocess.run(['node', BROWSER, work / 'offline', first, page / 'index-web.zx', expected], check=True)
                print('PASS', expected, 'preview live reload and offline parity', flush=True)
            continue
        if view:
            assert actual.keys() == wanted.keys()
            assert {k for k in actual if actual[k] != wanted[k]} == {'index.js'}
            script = (page / 'index.js').read_text()
            exports = json.loads(re.search(r'zxCompiled.zxExports=(.*);', script)[1])
            assert sorted(exports[-1]) == ['default', version + 'Greeting']
            for folder in [reference, page]:
                subprocess.run(['node', BROWSER, folder, version + ' theme browser'], check=True)
            print('PASS', version, 'hosted view and export map, no child tools or connections', flush=True)
            continue
        assert actual == wanted
        expected = label + ' true' + (' false' if hosted else '')
        subprocess.run(['node', BROWSER, page, expected], check=True)
        print('PASS', expected, 'five identical artifacts with no child tools or connections', flush=True)
    if mounted:
        source.write_text(source.read_text().replace('GreetingService', 'Greeting'))
        if hosted:
            missing_pack(args, page, offline, trace, actual)
        return
    if view and preview:
        return
    if view:
        image = page / 'index-web.zx'
        image.write_bytes(image.read_bytes()[:-1])
        result = subprocess.run(['node', BROWSER, page], capture_output=True, text=True)
        assert result.returncode and 'Compiled ZX checksum mismatch' in result.stderr, result.stderr
        return
    # A different service selection cannot reuse the old registration table.
    source.write_text(program.replace("service('storage')", "service('namespace')"))
    missing_pack(args, page, offline, trace, actual)


def check_typed(work):
    packs, reference, page = work / 'packs', work / 'reference', work / 'offline'
    source = work / 'app.ts'
    source.write_text("""import { service } from 'ziran';
import { answer } from './numbers.c';
const scroll = service('scroll');
console.log('answer', answer(), scroll('["absent",1]'));
""")
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'), ZIRAN_WEB_TYPED='multiply')
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    trace = work / 'trace'
    for factor in [6, 9]:
        (work / 'numbers.c').write_text(f"""#include <zx.h>
static int multiply(int n) {{return n ? {factor} + multiply(n - 1) : 0;}}
static zx_value answer(void) {{return zxv_number(multiply(7));}}
static void zx_module_init(void) {{zxv_export("answer", zxv_callback(answer));}}
""")
        settings = dict(env, ZIRAN_WEB_ENGINE='build')
        if factor == 6:
            settings['ZIRAN_WEB_PREPARE_PROVIDER'] = str(packs)
        subprocess.run([*args, reference / 'index'], env=settings, check=True)
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        assert len(actual) == 6 and actual['index-web.zx'] == artifacts(reference)['index-web.zx']
        for folder in [reference, page]:
            subprocess.run(['node', BROWSER, folder, f'answer {7 * factor} false'], check=True)
        code = page / 'index-typed.wasm'
        if factor == 6:
            first = code.read_bytes()
        else:
            assert first != code.read_bytes()
            code.write_bytes(first)
            result = subprocess.run(['node', BROWSER, page], capture_output=True, text=True)
            assert result.returncode and 'Compiled ZX checksum mismatch' in result.stderr, result.stderr
    print('PASS hosted console with direct Wasm edits and stale module rejection', flush=True)


def check_selected(work):
    packs, page = work / 'packs', work / 'offline'
    source = work / 'numbers.c'
    (work / 'ziran.toml').write_text('[package]\nname = "Numbers"\nentry = "numbers.c"\n')
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    trace = work / 'trace'
    for factor in [6, 9]:
        source.write_text(f'''#include <stdio.h>
#include <ziran_value.h>
static int multiply(int n) {{return n ? {factor} + multiply(n - 1) : 0;}}
int main(void) {{
  zx_value reply = zxv_call1(zxv_service("scroll"), zxv_string("[\\\"absent\\\",1]"));
  printf("answer %d %d\\n", multiply(7), zxv_equal(reply, zxv_string("false")));
  return 0;
}}
''')
        if factor == 6:
            settings = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs))
            subprocess.run([*args, work / 'reference/index'], env=settings, check=True)
            (work / 'compiled-functions.txt').write_text('# ziran-compiled-functions-v1\nnumbers.c\tmultiply\n')
        offline = dict(env, PATH='', ZIRAN_WEB_STOCK=str(packs))
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        assert 'index-typed.wasm' in actual, (actual.keys(), list(packs.iterdir()))
        subprocess.run(['node', BROWSER, page, f'answer {7 * factor} 1'], check=True)
        if factor == 6:
            # The exact LLVM image wins when both engines are available.
            reference = work / 'compiled'
            subprocess.run([*args, reference / 'index'], env=settings, check=True)
            subprocess.run([*args, page / 'index'], env=offline, check=True)
            actual, expected = artifacts(page), artifacts(reference)
            assert 'index-typed.wasm' not in actual and actual.keys() == expected.keys()
            assert {k for k in actual if actual[k] != expected[k]} == {'index.js'}
            assert f"zxCompiled.zxImage='{actual['index-web.zx']}'" in (page / 'index.js').read_text()
            for folder in [page, reference]:
                subprocess.run(['node', BROWSER, folder, 'answer 42 1'], check=True)
    print('PASS automatic hosted numeric list and edit', flush=True)


def check_waits(work):
    packs = work / 'packs'
    source = work / 'http.ts'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    reference = work / 'reference'
    page = work / 'offline'
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   XDG_CACHE_HOME=str(work / 'cache'))
    trace = work / 'trace'
    request = json.dumps(dict(op='execute', url='http://127.0.0.1/reply.txt', method='GET',
                              body='', timeout=5000, maxBytes=1000, headers=[]))
    programs = [
        ("http('{\"op\":\"caBundle\"}')", 'no_bundle'),
        (f"http('{request}')", 'local-response'),
        (f"http('{request}')", 'local-response'),
        ("http('execute')", 'request'),
        ("http('{\"op\":\"caBundle\"}')", 'no_bundle'),
    ]
    for i, (call, expected) in enumerate(programs):
        source.write_text(f"""import {{ service }} from 'ziran';
const http = service('http');
console.log('version {i}', {call});
""")
        settings = dict(env, ZIRAN_WEB_ENGINE='build')
        if i == 1:
            # An edit that now needs a suspended stack cannot use the first pack.
            missing_pack(args, page, offline, trace, actual)
        if i < 2:
            settings['ZIRAN_WEB_PREPARE_PROVIDER'] = str(packs)
        subprocess.run([*args, reference / 'index'], env=settings, check=True)
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        assert len(actual) == 5 and actual == artifacts(reference)
        # The Chromium route serves this file locally without an external server.
        reply = page / 'reply.txt'
        reply.write_text('local-response')
        subprocess.run(['node', BROWSER, page, expected], check=True)
        reply.unlink()
        print('PASS HTTP', i, expected, 'offline parity', flush=True)


if __name__ == '__main__':
    for preview in [False, True]:
        for hosted in [False, True]:
            with tempfile.TemporaryDirectory(prefix='zx-mounted-') as work:
                check(Path(work), hosted, True, preview, mounted=True)
        for hosted, view in [(False, False), (True, False), (True, True)]:
            with tempfile.TemporaryDirectory(prefix='zx-services-') as work:
                check(Path(work), hosted, view, preview)
    with tempfile.TemporaryDirectory(prefix='zx-hosted-typed-') as work:
        check_typed(Path(work))
    with tempfile.TemporaryDirectory(prefix='zx-hosted-list-') as work:
        check_selected(Path(work))
    with tempfile.TemporaryDirectory(prefix='zx-http-') as work:
        check_waits(Path(work))
