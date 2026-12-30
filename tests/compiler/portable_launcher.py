"""Exercise local image selection, version checks and the single mixed build retry."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / 'build/ziran-compile'


def check(work):
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_COMPILER_IMAGES=str(work),
               XDG_CACHE_HOME=str(work / 'cache'))
    for name in ('typescript', 'lua', 'kotlin', 'all'):
        selection = ['--languages', name] if name != 'all' else []
        subprocess.run(['python3', '-B', ROOT / 'src/compiler/tools/bootstrap.py', *selection,
                        '-o', work / (name + '.zx')], check=True, cwd=ROOT, env=env)
    source = work / 'main.ts'
    source.write_text('console.log(42)\n')
    markers = work / 'cache/ziran/compilers'

    def build(label, success=True):
        out = work / (label + '.zx')
        args = ['build', source, '--target', 'zx', '-o']
        result = subprocess.run([ROOT / 'ziran', 'portable', *args, out], env=env,
                                cwd=work, capture_output=True, text=True, timeout=90)
        assert (result.returncode == 0) == success, (label, result.stderr[-500:])
        if success:
            reference = work / (label + '-reference.zx')
            subprocess.run([HOST, *args, reference], env=env, check=True, cwd=work)
            assert reference.read_bytes() == out.read_bytes(), label
        else:
            assert not out.exists()
        return result.stderr

    build('simple')
    assert not list(markers.glob('*'))
    source.write_text('const broken = ;\n')
    assert build('invalid', False) and not list(markers.glob('*'))
    (work / 'sum.c').write_text('int sum(int a, int b) { return a+b; }\n')
    source.write_text('import {sum} from "./sum.c"; console.log(sum(3,4))\n')
    build('mixed')
    assert len(list(markers.glob('*'))) == 1
    # A cached mixed build must not open the single-language image again.
    (work / 'typescript.zx').rename(work / 'disabled.zx')
    build('remembered')
    # An independent image directory must make its own selection, even if
    # the complete image there predates the first directory's marker.
    alternate = work / 'alternate'
    alternate.mkdir()
    (alternate / 'all.zx').symlink_to(work / 'all.zx')
    env['ZIRAN_COMPILER_IMAGES'] = str(alternate)
    assert 'missing portable compiler' in build('different-sdk', False)
    env['ZIRAN_COMPILER_IMAGES'] = str(work)
    (work / 'disabled.zx').rename(work / 'typescript.zx')
    previous = source
    source = work / 'main.lua'
    source.write_text('local lib = require("./sum.c")\nprint(lib.sum(3,4))\n')
    build('lua-c')
    assert len(list(markers.glob('*'))) == 2
    assert subprocess.check_output([HOST, 'run', work / 'lua-c.zx'], env=env, cwd=work) == b'7\n'
    (work / 'lua.zx').unlink()
    build('lua-c-remembered')
    (work / 'client').mkdir()
    (work / 'values').mkdir()
    source = work / 'client/Main.kt'
    source.write_text('package client\nimport values.Sum as Numbers\n'
                      'fun main() { println(Numbers.add(3, 4)) }\n')
    java = work / 'values/Sum.java'
    java.write_text('package wrong; public class Sum {}\n')
    assert 'does not match values.Sum' in build('wrong-package', False)
    assert len(list(markers.glob('*'))) == 2
    java.write_text('package values; public class Sum { '
                    'public static int add(int a, int b) { return a + b; } }\n')
    build('kotlin-java')
    assert len(list(markers.glob('*'))) == 3
    assert subprocess.check_output([HOST, 'run', work / 'kotlin-java.zx'], env=env, cwd=work) == b'7\n'
    (work / 'kotlin.zx').unlink()
    build('kotlin-java-remembered')
    source = previous
    # A local file URI exercises the actual transfer and hash checks offline.
    catalog = work / 'sdk/images.sha256'
    subprocess.run(['python3', '-B', ROOT / 'tools/compiler-catalog.py', '--base', work.as_uri(),
                    '-o', catalog, work / 'typescript.zx', work / 'all.zx'], env=env, check=True)
    env['ZIRAN_COMPILER_IMAGES'] = str(catalog.parent)
    env['XDG_CACHE_HOME'] = str(work / 'download-cache')
    downloads = work / 'download-cache/ziran/compilers/images'
    source.write_text('console.log(42)\n')
    assert 'downloading typescript' in build('download')
    cached, = downloads.glob('*.zx')
    cached.write_bytes(b'broken')
    assert 'downloading typescript' in build('repaired')
    source.write_text('import {sum} from "./sum.c"; console.log(sum(3,4))\n')
    assert 'downloading all' in build('download-mixed')
    assert len(list(downloads.glob('*.zx'))) == 2
    (work / 'typescript.zx').rename(work / 'disabled.zx')
    (work / 'all.zx').rename(work / 'complete.zx')
    assert 'downloading' not in build('offline-mixed')
    source.write_text('console.log(9)\n')
    assert 'downloading' not in build('offline')
    cached.unlink()
    (work / 'typescript.zx').write_bytes(b'wrong digest')
    assert 'digest mismatch' in build('bad-download', False)
    assert not cached.exists() and not list(downloads.glob('.download.*'))
    (work / 'disabled.zx').replace(work / 'typescript.zx')
    (work / 'complete.zx').rename(work / 'all.zx')
    env['ZIRAN_COMPILER_IMAGES'] = str(work)
    env['XDG_CACHE_HOME'] = str(work / 'cache')
    source.write_text('console.log(7)\n')
    (work / 'all.zx').write_bytes(b'invalid image')
    build('edited')
    (work / 'all.zx').unlink()
    source.write_text('import {sum} from "./sum.c"; console.log(sum(4,5))\n')
    assert 'no C support' in build('missing', False)
    print('PASS portable selection, syntax errors, mixed restart and cache')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='portable-launcher-') as directory:
        check(Path(directory))
