#!/usr/bin/env python3
"""Compare a plain application's prepared LLVM selection and numeric edits."""
from pathlib import Path
import shutil
import subprocess
import tempfile

from web_stock import BROWSER, COMPILER, ENV, ROOT, artifacts


def check(work):
    packs, page, reference = work / 'packs', work / 'offline', work / 'reference'
    source, selection, trace = work / 'numbers.c', work / 'compiled-functions.txt', work / 'trace'
    (work / 'ziran.toml').write_text('[package]\nname = "Numbers"\nentry = "numbers.c"\n')
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    packs.mkdir()
    subprocess.run(['node', '--experimental-transform-types', '--input-type=module', '-e',
                    "import {buildStock} from './tools/web/stock.ts'; await buildStock(process.argv[1],['console']);",
                    packs], cwd=ROOT, env=env, check=True)
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    prepare = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs))
    offline = dict(env, ZIRAN_WEB_STOCK=str(packs), HOME=str(work), XDG_CACHE_HOME=str(work / 'cache'))

    def build(reject=None):
        result = subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                                 '-o', trace, *args, page / 'index'], capture_output=True,
                                env=offline if reject else dict(offline, PATH=''))
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        if reject:
            assert result.returncode and reject in result.stderr, result.stderr
        else:
            assert not result.returncode, result.stderr
        return artifacts(page)

    source.write_text('''#include <stdio.h>
static int multiply(int n) {return n ? 6 + multiply(n - 1) : 0;}
static void show(int n) {printf("answer %d\\n", n);}
int main(void) {show(multiply(7));return 0;}
''')
    header = '# ziran-compiled-functions-v1\n'
    selection.write_text(header + 'numbers.c\tshow\n')
    subprocess.run([*args, reference / 'index'], env=prepare, check=True)
    actual, expected = build(), artifacts(reference)
    assert len(actual) == 5 and actual.keys() == expected.keys()
    assert {k for k in actual if actual[k] != expected[k]} == {'index.js'}
    assert f"zxCompiled.zxImage='{actual['index-web.zx']}'" in (page / 'index.js').read_text()
    for folder in [page, reference]:
        subprocess.run(['node', BROWSER, folder, 'answer 42'], check=True)
    selection.write_text(header + 'numbers.c\tshow\nnumbers.c\tmultiply\n')
    assert build(b'unsupported compiled ZX function list') == actual
    selection.write_text(header + 'numbers.c\tshow\n')
    source.write_text(source.read_text().replace('6 +', '9 +'))
    assert build(b'unsupported compiled ZX function list') == actual
    selection.write_text(header + 'numbers.c\tmultiply\n')
    assert 'index-typed.wasm' in build()
    subprocess.run(['node', BROWSER, page, 'answer 63'], check=True)
    # Whole-image LLVM must never pick a selective pack or a live engine.
    source.write_text(source.read_text().replace('9 +', '6 +'))
    selection.write_text(header + 'numbers.c\tshow\n')
    offline['ZIRAN_WEB_AOT'] = '1'
    previous = artifacts(page)
    assert build(b'missing web SDK pack') == previous
    prepare['ZIRAN_WEB_AOT'] = '1'
    subprocess.run([*args, reference / 'index'], env=prepare, check=True)
    whole, expected = build(), artifacts(reference)
    assert len(whole) == 5 and whole.keys() == expected.keys()
    assert {k for k in whole if whole[k] != expected[k]} == {'index.js'}
    assert 'zxLiveCode' not in (page / 'index-native-module.mjs').read_text()
    for folder in [page, reference]:
        subprocess.run(['node', BROWSER, folder, 'answer 42'], check=True)
    selection.unlink()
    assert build() == whole
    source.write_text(source.read_text().replace('6 +', '9 +'))
    assert build(b'missing web SDK pack') == whole
    image = page / 'index-web.zx'
    image.write_bytes(image.read_bytes()[:-1])
    failure = subprocess.run(['node', BROWSER, page], capture_output=True, text=True)
    assert failure.returncode and 'Compiled ZX checksum mismatch' in failure.stderr, failure.stderr
    print('PASS selective and whole LLVM packs, image and list checks, direct numeric edit')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='zx-compiled-list-') as folder:
        check(Path(folder))
