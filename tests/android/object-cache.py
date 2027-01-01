#!/usr/bin/env python3
"""The Android build keeps one object for each source in the build folder of its module.

Two projects with other paths share the objects of the SDK, and each object is what a fresh
compilation gives. Only real changes compile again, and a new object replaces the old one."""
import os
from pathlib import Path
import resource
import shlex
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SDK = Path(os.environ.get('ANDROID_SDK_ROOT', Path.home() / 'Android/Sdk'))
NDK = Path(os.environ.get('ANDROID_NDK_HOME') or sorted((SDK / 'ndk').iterdir())[-1])
TOOLCHAIN = NDK / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
FLAGS = ['-flto=thin', '-gline-tables-only', '-fPIC', '-ffile-compilation-dir=.']
SHARED = 'src/zx/pattern_missing.c'


def objects(folder):
    return {path: path.stat().st_ino for path in Path(folder).rglob('*.o')}


class App:
    def __init__(self, work, name, toolchain=TOOLCHAIN):
        self.root, self.work, self.toolchain = work / name, work, toolchain
        self.build = self.root / 'build/android'
        self.build.mkdir(parents=True, exist_ok=True)
        (self.root / 'ziran.toml').write_text(f'name = "{name}"\n')
        (self.root / 'main.tsx').write_text('export {};\n')
        (self.root / 'native.c').write_text('#include "value.h"\nint native(void) { return VALUE; }\n')
        (self.root / 'value.h').write_text('#define VALUE 3\n')
        self.units = ['app.ll', 'module-a.ll']
        for unit in self.units:
            (self.build / unit).write_text(f'define i32 @{unit[:-3].replace("-", "_")}() {{ ret i32 1 }}\n')

    def command(self, cc, optimization):
        return [self.toolchain / cc, optimization, *FLAGS, f'-DUNUSED="{self.root}"', f'-I{ROOT}/src',
                f'-ffile-prefix-map={ROOT}=.', f'-ffile-prefix-map={self.root}=/ziran-android-project',
                f'-ffile-prefix-map={self.build}=/ziran-android-build']

    def compile(self, cc='aarch64-linux-android21-clang', optimization='-O2', files=1024):
        out = self.build / 'libs'
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir()
        command = self.command(cc, optimization)
        units = [(ROOT, self.build / unit, *command, '-Wno-override-module') for unit in self.units]
        units += [(ROOT, SHARED, *command), (self.root, 'native.c', *command)]
        env = dict(os.environ, BUILD=str(self.build), PROJECT=str(self.root), SQLITE='', CRYPTO_PREFIX='',
                   BUILD_DIR=str(self.work / 'sdk'), ZIRAN_BUILD_TIMINGS='1')
        done = subprocess.run(
            [ROOT / 'tools/android-objects.py', 'android-test', self.root / 'main.tsx', out,
             ROOT / 'build/ziran-compile', self.toolchain / cc, *FLAGS, optimization, '-shared', '-nostdlib',
             '-Wl,--unresolved-symbols=ignore-all', '-o', 'libtest.so', '@objects'],
            input=''.join(f'{word}\0' for unit in units for word in [*unit, '']).encode(), env=env,
            capture_output=True, preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_NOFILE, (files, files)))
        assert not done.returncode, done.stderr.decode()
        assert (out / 'libtest.so').is_file()
        return int(done.stderr.decode().split('reused=')[1].split()[0])


def routes(work):
    """Only the files that prepare the app's services get the header with their names."""
    build, glue = work / 'routing', NDK / 'sources/android/native_app_glue/android_native_app_glue.c'
    build.mkdir()
    source = (ROOT / 'android/build.sh').read_text()
    function = source[source.index('compile_source() {'):source.index('ABIS=${')]
    env = dict(os.environ, BUILD=str(build), PROJECT=str(work), ZIRAN_ROOT=str(ROOT), SQLITE=str(work / 'sqlite'),
               NDK=str(NDK), TOOLCHAIN=str(TOOLCHAIN), CRYPTO_PREFIX='', GLUE=str(glue), CFLAGS='-Os',
               LTO_FLAGS='-Os', cc='clang', out=str(build), SQLITE_SOURCE='')
    for unit, expected in ((SHARED, []), ('src/platform/android/zx_host.c', [build / 'services.h']),
                           ('modules/love/window_android.c', [build / 'services.h']),
                           (glue, [build / 'android-exports.h'])):
        units = build / 'units'
        units.unlink(missing_ok=True)
        subprocess.run(['sh', '-c', f'set -eu\n{function}\ncompile_source {shlex.quote(str(unit))}'],
                       env=env, check=True)
        words = units.read_text().split('\0')
        assert words[-2:] == ['', ''] and '' not in words[:-2], words
        headers = [Path(words[i + 1]) for i, word in enumerate(words) if word == '-include']
        assert headers == expected, (unit, headers)


def main():
    with tempfile.TemporaryDirectory(prefix='android-objects-') as temporary:
        work = Path(temporary)
        routes(work)
        one, two = App(work, 'one'), App(work, 'two')
        assert one.compile() == 0
        assert one.compile() == 4
        # The other project has its own units and shares those of the SDK.
        assert two.compile() == 1
        fresh = work / 'fresh.o'
        subprocess.run([*two.command('aarch64-linux-android21-clang', '-O2'), '-c', SHARED, '-o', fresh],
                       cwd=ROOT, check=True)
        kept = next(path for path in objects(work / 'sdk') if path.name.endswith('pattern_missing.o'))
        assert kept.read_bytes() == fresh.read_bytes(), 'a kept object must be what a fresh build gives'
        before = objects(work)
        # A change counts even when the file keeps its time.
        header = one.root / 'value.h'
        stamp = header.stat()
        header.write_text('#define VALUE 7\n')
        os.utime(header, ns=(stamp.st_atime_ns, stamp.st_mtime_ns))
        assert one.compile() == 3
        changed = {path for path, inode in objects(work).items() if before.get(path) != inode}
        assert {path.name for path in changed if 'parts' in path.parts} == {'native.o'}, changed
        assert one.compile(optimization='-O3') == 0
        assert one.compile('armv7a-linux-androideabi21-clang') == 0
        assert set(objects(work)) == set(before), 'another setting must replace the objects'
        # A module that is gone, and what a killed build left.
        one.units.pop()
        folder = kept.parent
        (folder / '.staged-old').mkdir()
        assert one.compile(optimization='-O3') == 0
        assert not (folder / '.staged-old').exists()
        assert not list((one.root / 'build/parts').rglob('module-a.*'))
        # An app can have more objects than a process may have open files.
        large = App(work, 'large')
        large.units = ['app.ll', *(f'module-{number}.ll' for number in range(70))]
        for number, unit in enumerate(large.units):
            (large.build / unit).write_text(f'define i32 @large_{number}() {{ ret i32 {number} }}\n')
        large.compile(files=64)
        assert large.compile(files=64) == 73
        # A changed compiler with the same version text.
        wrappers = work / 'toolchain'
        wrappers.mkdir()
        for name in ('clang', 'ld.lld'):
            (wrappers / name).symlink_to(TOOLCHAIN / name)
        driver = wrappers / 'aarch64-linux-android21-clang'
        for text, reused in (('', 0), ('', 3), ('# changed\n', 0)):
            driver.write_text(f'#!/bin/sh\n{text}exec {shlex.quote(str(TOOLCHAIN / driver.name))} "$@"\n')
            driver.chmod(0o755)
            one.toolchain = wrappers
            assert one.compile() == reused
        header.unlink()
        try:
            one.compile()
        except AssertionError as error:
            assert 'value.h' in str(error)
        else:
            raise AssertionError('a build without its header passed')
    print('PASS Android objects: one for each source, shared by projects, equal to a fresh build')


if __name__ == '__main__':
    main()
