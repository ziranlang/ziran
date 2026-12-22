#!/usr/bin/env python3
"""Check real NDK ThinLTO object reuse and dependency/ABI invalidation."""
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    sdk = Path(os.environ.get('ANDROID_SDK_ROOT', Path.home() / 'Android/Sdk'))
    ndk = Path(os.environ['ANDROID_NDK_HOME']) if 'ANDROID_NDK_HOME' in os.environ else sorted((sdk / 'ndk').iterdir())[-1]
    toolchain = ndk / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
    source = (ROOT / 'android/build.sh').read_text()
    functions = source[source.index('compiler_identity() {'):source.index('# Each job takes a token')]
    source_function = source[source.index('compile_source() {'):source.index('ABIS=${')]
    toolchain_id = subprocess.check_output(['sha256sum', str(toolchain / 'clang')], text=True)
    cache_home = Path(os.environ.get('XDG_CACHE_HOME', ''))
    if not cache_home.is_absolute():
        cache_home = Path.home() / '.cache'
    scratch = cache_home / 'ziran/projects' / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'tests'
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as temporary:
        work = Path(temporary)
        cache = work / 'objects'
        cache.mkdir()
        (work / 'unit.c').write_text('#include "value.h"\nint answer(void) { return VALUE; }\n')
        header = work / 'value.h'
        header.write_text('#define VALUE 3\n')

        def compile(abi, operation, optimization='-O2', project='app-one', compiler_root=toolchain, direct=False, map_package=False):
            build = work / operation
            build.mkdir(exist_ok=True)
            target = build / 'unit.o'
            compiler = compiler_root / (abi + '-clang')
            project_cache = work / ('cache-' + project)
            sqlite = project_cache / 'dependencies/sqlite'
            sqlite.mkdir(parents=True, exist_ok=True)
            shared_header = ('extern volatile int external_value;\n'
                             '__attribute__((noinline)) static int shared_read(void) { return external_value + 19; }\n')
            (sqlite / 'shared.h').write_text(shared_header)
            includes = project_cache / 'packages/module/include'
            includes.mkdir(parents=True, exist_ok=True)
            (includes / 'physical.h').write_text(shared_header)
            command = [str(compiler), optimization, '-flto=thin', '-gline-tables-only',
                       '-fPIC', '-ffile-compilation-dir=.',
                       '-ffile-prefix-map=' + str(build) + '=/ziran-android-build',
                       '-ffile-prefix-map=' + str(work / project) + '=/ziran-android-project',
                       '-ffile-prefix-map=' + str(sqlite) + '=/ziran-android-sqlite',
                       '-I' + str(sqlite), '-iquote', str(project_cache / 'packages/module/include'),
                       '-DAPP_PATH="' + str(work / project) + '"',
                       '-DBUILD_PATH="' + str(build) + '"']
            if map_package:
                command.append('-ffile-prefix-map=' + str(includes) + '=.')
            if direct:
                subprocess.run([*command, '-c', 'unit.c', '-o', str(target)], cwd=work, check=True)
                return target.read_bytes(), 'compiled'
            env = dict(os.environ, OBJECT_CACHE=str(cache), BUILD=str(build),
                       PROJECT=str(work / project), TOOLCHAIN=str(compiler_root), toolchain_id=toolchain_id,
                       ZIRAN_ROOT=str(ROOT), SQLITE=str(sqlite), PROJECT_CACHE=str(project_cache),
                       ZIRAN_BUILD_TIMINGS='1')
            script = ('set -eu\n' + functions + '\ncompiler_id=$(compiler_identity ' +
                      shlex.quote(compiler.name) + ')\ncompile_object ' +
                      shlex.join([str(target), 'unit.c', *command]))
            subprocess.run(['sh', '-c', script], cwd=work, env=env, check=True)
            return target.read_bytes(), Path(str(target) + '.timing').read_text().split('\t')[0]

        for abi in ('armv7a-linux-androideabi21', 'aarch64-linux-android21'):
            first, status = compile(abi, 'first')
            assert status == 'compiled'
            second, status = compile(abi, 'second')
            assert status == 'reused' and first == second
            shared, status = compile(abi, 'second', project='app-two')
            assert status == 'reused' and first == shared
            actual, _ = compile(abi, 'uncached', project='app-two', direct=True)
            assert actual == first, 'cache hit must match fresh codegen with the second app flags'
            _, status = compile(abi, 'second', '-O3')
            assert status == 'compiled'
            stamp = header.stat()
            header.write_text('#define VALUE 7\n')
            os.utime(header, ns=(stamp.st_atime_ns, stamp.st_mtime_ns))
            changed, status = compile(abi, 'second')
            assert status == 'compiled' and changed != first
            header.write_text('#define VALUE 3\n')
        assert len(list(cache.glob('*.o'))) == 6
        header.unlink()
        try:
            compile('armv7a-linux-androideabi21', 'second')
            raise AssertionError('failed preprocessing accepted as a cache key')
        except subprocess.CalledProcessError:
            pass
        assert not list(work.glob('*/unit.o.input')), 'preprocessing spill left behind'
        header.write_text('#define VALUE 3\n')
        (work / 'unit.c').write_text('#include <shared.h>\nint answer(void) { return shared_read(); }\n')
        for abi in ('armv7a-linux-androideabi21', 'aarch64-linux-android21'):
            first, status = compile(abi, 'first')
            assert status == 'compiled'
            second, status = compile(abi, 'second', project='app-two')
            assert status == 'reused' and first == second, 'remapped dependency headers must share'
            actual, _ = compile(abi, 'uncached', project='app-two', direct=True)
            assert actual == first, 'line-marker normalization must match real debug prefix maps'
        (work / 'unit.c').write_text('#include "physical.h"\nint answer(void) { return shared_read(); }\n')
        first, status = compile('armv7a-linux-androideabi21', 'first')
        assert status == 'compiled'
        second, status = compile('armv7a-linux-androideabi21', 'second', project='app-two')
        assert status == 'compiled' and first != second, 'unmapped debug paths must invalidate'
        for abi in ('armv7a-linux-androideabi21', 'aarch64-linux-android21'):
            first, status = compile(abi, 'first', map_package=True)
            assert status == 'compiled'
            second, status = compile(abi, 'second', project='app-two', map_package=True)
            assert status == 'reused' and first == second, 'mapped package headers must share'
            actual, _ = compile(abi, 'uncached', project='app-two', direct=True, map_package=True)
            assert actual == first, 'package path normalization must match fresh codegen'
        (work / 'unit.c').write_text('const char *build_path(void) { return BUILD_PATH; }\n')
        first, status = compile('armv7a-linux-androideabi21', 'first')
        assert status == 'compiled'
        second, status = compile('armv7a-linux-androideabi21', 'second')
        assert status == 'compiled' and first != second, 'real build path strings must keep their value'
        # A runtime string containing a real project path must keep its value,
        # even though equivalent prefix-map and unused include flags can share.
        (work / 'unit.c').write_text('const char *app_path(void) { return APP_PATH; }\n')
        first, status = compile('armv7a-linux-androideabi21', 'first')
        assert status == 'compiled'
        second, status = compile('armv7a-linux-androideabi21', 'second', project='app-two')
        assert status == 'compiled' and first != second
        wrappers = work / 'toolchain'
        wrappers.mkdir()
        driver = wrappers / 'armv7a-linux-androideabi21-clang'
        original = toolchain / driver.name
        script = ('#!/bin/sh\nfor option do\n'
                  '    if [ "$option" = -c ]; then sleep 0.05; fi\n'
                  'done\nexec ' + shlex.quote(str(original)) + ' "$@"\n')
        driver.write_text(script)
        driver.chmod(0o755)
        _, status = compile('armv7a-linux-androideabi21', 'first', compiler_root=wrappers)
        assert status == 'compiled'
        (work / 'unit.c').write_text('int answer(void) { return 123458; }\n')
        with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
            results = list(pool.map(lambda operation: compile('armv7a-linux-androideabi21', operation,
                compiler_root=wrappers), ('parallel-first', 'parallel-second')))
        statuses = sorted(result[1] for result in results)
        assert statuses == ['compiled', 'reused'], statuses
        assert results[0][0] == results[1][0]
        driver.write_text(script + '# same --version, updated driver\n')
        _, status = compile('armv7a-linux-androideabi21', 'first', compiler_root=wrappers)
        assert status == 'compiled', 'driver update with unchanged --version must invalidate'
        # Exercise the production source router as well as object lookup. An
        # immutable module must not acquire an app's unrelated service prelude.
        flags = work / 'flags.json'
        build = work / 'routing'
        build.mkdir()
        env = dict(os.environ, BUILD=str(build), PROJECT=str(work), ZIRAN_ROOT=str(ROOT),
                   SQLITE=str(work / 'sqlite'), NDK=str(ndk), TOOLCHAIN=str(toolchain),
                   CRYPTO_PREFIX='', GLUE=str(ndk / 'sources/android/native_app_glue/android_native_app_glue.c'),
                   CFLAGS='-Os -flto=thin -fPIC', LTO_FLAGS='-Os -flto=thin -fPIC',
                   cc='armv7a-linux-androideabi21-clang', out=str(build),
                   FLAGS=str(flags), OBJECT_CACHE=str(cache), toolchain_id=toolchain_id,
                   ZIRAN_BUILD_TIMINGS='1')
        router = '''start_object() {
    python3 -c 'import json,os,sys; json.dump(sys.argv[1:],open(os.environ["FLAGS"],"w"))' "$@"
}
object_count=0
objects=
'''
        for unit, expected in [
                (str(work / 'unit.c'), []),
                ('src/platform/android/zx_host.c', [str(build / 'services.h')]),
                ('modules/love/window_android.c', [str(build / 'services.h')]),
                (env['GLUE'], [str(build / 'android-exports.h')])]:
            script = 'set -eu\n' + source_function + router + '\ncompile_source ' + shlex.quote(unit)
            subprocess.run(['sh', '-c', script], env=env, check=True)
            routed = json.loads(flags.read_text())
            headers = [routed[i + 1] for i, flag in enumerate(routed[:-1]) if flag == '-include']
            assert headers == expected, (unit, headers)
        # Removing the unrelated preludes must preserve optimized module bytes.
        (work / 'unit.c').write_text('int answer(void) { return 42; }\n')
        (build / 'services.h').write_text('typedef struct ZxRuntime ZxRuntime;\n'
            'void unused_register(ZxRuntime *,void *);\n'
            'static inline void prepare(ZxRuntime *r,void *p){unused_register(r,p);}\n'
            '#define ZIRAN_PREPARE_SERVICES prepare\n')
        (build / 'android-exports.h').write_text('#include <android/native_activity.h>\n'
            '__attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity *,void *,size_t);\n')
        for abi in ('armv7a-linux-androideabi21', 'aarch64-linux-android21'):
            compiler = toolchain / (abi + '-clang')
            command = [str(compiler), '-Os', '-flto=thin', '-fPIC', '-gline-tables-only',
                       '-ffile-compilation-dir=.', '-c', 'unit.c']
            clean, original = build / 'clean.o', build / 'original.o'
            subprocess.run([*command, '-o', str(clean)], cwd=work, check=True)
            subprocess.run([*command, '-include', str(build / 'services.h'),
                            '-include', str(build / 'android-exports.h'), '-o', str(original)],
                           cwd=work, check=True)
            assert clean.read_bytes() == original.read_bytes(), abi
        # One process looks up all generated units with the key of a single lookup.
        tool, units = ROOT / 'tools/android-object-key.py', build / 'units.list'
        roots = ['compiler', str(build), str(work), '', '', '']
        for name in ('one.ll', 'two.ll'):
            (build / name).write_text(f'; {name}\n')
        units.write_text('one.ll\ntwo.ll\n')
        key = subprocess.check_output([sys.executable, str(tool), str(build / 'two.ll'), str(build / 'two.ll'),
                                       *roots, 'clang', '-Os'], text=True).strip()
        (cache / (key + '.o')).write_bytes(b'cached object')

        def reuse(*flags):
            found = work / ('reuse' + ''.join(flags))
            found.mkdir()
            subprocess.run([sys.executable, str(tool), '--reuse', str(cache), str(found), str(units), *roots,
                            'clang', *flags], env=env, check=True)
            return found, sorted(path.name for path in found.iterdir())

        found, names = reuse('-Os')
        assert names == ['2.o', '2.o.timing', '2.reused'], names
        assert (found / '2.o').read_bytes() == b'cached object'
        assert reuse('-O2')[1] == [], 'other flags must not reuse an object'
        (build / 'two.ll').write_text('; changed\n')
        units.write_text('two.ll\n')
        found.rename(work / 'reused-before')
        assert reuse('-Os')[1] == [], 'a changed unit must not reuse an object'
    print('PASS Android cache: real ARMv7/ARM64 ThinLTO reuse across apps/operation paths, '
          'fresh-codegen equivalence, flags/header/ABI/driver invalidation, concurrent compile-once, '
          'preserved path strings, entry prelude routing and byte-identical -Os module objects')


if __name__ == '__main__':
    main()
