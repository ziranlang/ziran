#!/usr/bin/env python3
"""A local service can always suspend or select a different C executor provider."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, ROOT, artifacts


def check(work, executor):
    provider = work / 'delay'
    provider.mkdir()
    web = dict(sources=['delay.c'], adapter='adapter.js', register='register_delay',
               features=['host-suspension'])
    manifest = dict(web=web)
    if executor:
        manifest['webExecutor'] = dict(sources=['value.c'], register='register_value')
    (provider / 'service.json').write_text(json.dumps(manifest))
    (provider / 'adapter.js').write_text('addToLibrary({});\n')
    (provider / 'delay.c').write_text('''#include "platform/web/service.h"
#include <emscripten.h>
static void finish(void *context) {
  static const uint16_t result[] = {'o', 'k'};
  zx_web_service_complete((int)(intptr_t)context, result, 2);
}
static void delay(void *state, ptrdiff_t size, int ticket) {
  (void)state;
  (void)size;
  emscripten_async_call(finish, (void *)(intptr_t)ticket, 5);
}
void register_delay(ZxRuntime *runtime, void *host) {
  (void)runtime;
  (void)host;
  zx_web_register_async_service("delay", delay, NULL, NULL);
}
''')
    (provider / 'value.c').write_text('''#include "platform/web/service.h"
static ZxValue immediate(ZxRuntime *runtime, void *state, ZxValue request) {
  (void)state;
  (void)request;
  return zx_utf8(runtime, "immediate");
}
void register_value(ZxRuntime *runtime, void *host) {
  (void)runtime;
  (void)host;
  zx_web_register_value_service("delay", immediate, NULL, NULL);
}
''')
    source = work / 'main.ts'
    (work / 'ziran.toml').write_text('[app]\nsource = "main.ts"\n[services]\ndelay = "delay"\n[dependencies]\n')
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    subprocess.run([ROOT / 'ziran', 'update'], cwd=work, env=env, check=True)
    packs, page, reference, trace = work / 'packs', work / 'offline', work / 'source', work / 'trace'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    settings = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs))
    offline = dict(env, PATH='', HOME=str(work), XDG_CACHE_HOME=str(work / 'cache'), ZIRAN_WEB_STOCK=str(packs))
    api = 'valueService' if executor else 'service'
    for version in ['first', 'edited']:
        source.write_text(f"import {{ {api} }} from 'ziran';\nconsole.log('{version}', {api}('delay')('test'));\n")
        subprocess.run([*args, reference / 'index'], cwd=work, env=settings, check=True)
        settings.pop('ZIRAN_WEB_PREPARE_PROVIDER', None)
        pack, = packs.glob('*.pack')
        assert ('-suspend-' in pack.name) == (not executor), pack
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], cwd=work, env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        actual = artifacts(page)
        assert len(actual) == 5 and actual == artifacts(reference), actual
        expected = version + (' immediate' if executor else ' ok')
        subprocess.run(['node', BROWSER, page, expected], check=True)
        print('PASS', expected, 'offline provider', flush=True)

    if executor:
        return
    # Only the caller waits. Numeric callees can bind to this same engine
    # before and after a ticket completes, including after a code edit.
    source = work / 'numbers.c'
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    for factor in [6, 9]:
        source.write_text(f"""#include <stdio.h>
#include <ziran_value.h>
static int multiply(int n) {{return n ? {factor} + multiply(n - 1) : 0;}}
int main(void) {{
  int before = multiply(7);
  zx_value result = zxv_call1(zxv_service("delay"), zxv_string("test"));
  printf("%d %d %d\\n", before, zxv_equal(result, zxv_string("ok")), multiply(7));
  return 0;
}}
""")
        if factor == 6:
            prepare = dict(settings, ZIRAN_WEB_PREPARE_PROVIDER=str(packs))
            subprocess.run([*args, reference / 'index'], cwd=work, env=prepare, check=True)
            subprocess.run(['node', BROWSER, reference, '42 1 42'], check=True)
            (work / 'compiled-functions.txt').write_text('# ziran-compiled-functions-v1\nnumbers.c\tmultiply\n')
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], cwd=work, env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        assert (page / 'index-typed.wasm').is_file()
        expected = f'{7 * factor} 1 {7 * factor}'
        subprocess.run(['node', BROWSER, page, expected], check=True)
        print('PASS', expected, 'direct Wasm across host suspension', flush=True)


if __name__ == '__main__':
    for executor in [False, True]:
        with tempfile.TemporaryDirectory(prefix='zx-provider-waits-') as folder:
            check(Path(folder), executor)
