#!/usr/bin/env python3
"""Exercise production module emission, relocation invariance and optimized links."""
import importlib.util
import io
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import tempfile
from contextlib import redirect_stderr
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'src/compiler'
spec = importlib.util.spec_from_file_location('compiler_cache', ROOT / 'tools/compiler-cache.py')
cache_helper = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cache_helper)
size_spec = importlib.util.spec_from_file_location('native_ir_size',
                                                  COMPILER / 'tools/native-ir-size.py')
ir_size = importlib.util.module_from_spec(size_spec)
size_spec.loader.exec_module(ir_size)


def run(*command):
    subprocess.run(command, check=True)


def android_units(work, outputs, dependency, backend_reuse=False):
    sdk = Path(os.environ.get('ANDROID_SDK_ROOT', Path.home() / 'Android/Sdk'))
    ndk = Path(os.environ['ANDROID_NDK_HOME']) if 'ANDROID_NDK_HOME' in os.environ else sorted((sdk / 'ndk').iterdir())[-1]
    toolchain = ndk / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
    script = (ROOT / 'android/build.sh').read_text()
    functions = script[script.index('compiler_identity() {'):script.index('# Each job takes a token')]
    toolchain_id = subprocess.check_output(['sha256sum', str(toolchain / 'clang')], text=True)
    for abi in ('armv7a-linux-androideabi21', 'aarch64-linux-android21'):
        cache = work / (abi + '-' + outputs[0].name +
                        ('-backend-cache' if backend_reuse else '-cache'))
        cache.mkdir(exist_ok=True)
        compiler = toolchain / (abi + '-clang')
        dependency_bytes = None
        link_flags = []
        backend_entries = set()
        backend_misses = []
        if backend_reuse:
            backend = cache / 'thinlto'
            backend.mkdir()
            link_flags.append('-Wl,--thinlto-cache-dir=' + str(backend))
        for variant, output in enumerate(outputs):
            files = (output / 'units.list').read_text().splitlines()
            objects = []
            for name in files:
                target = output / (abi + name + '.o')
                command = [str(compiler), '-Os', '-flto=thin', '-fPIC', '-Wno-override-module']
                env = dict(os.environ, OBJECT_CACHE=str(cache), BUILD=str(output),
                           PROJECT=str(work), TOOLCHAIN=str(toolchain), toolchain_id=toolchain_id,
                           ZIRAN_ROOT=str(ROOT), SQLITE=str(work), PROJECT_CACHE=str(work),
                           ZIRAN_BUILD_TIMINGS='1')
                shell = ('set -eu\n' + functions + '\ncompiler_id=$(compiler_identity ' +
                         shlex.quote(compiler.name) + ')\ncompile_object ' +
                         shlex.join([str(target), str(output / name), *command]))
                subprocess.run(['sh', '-c', shell], cwd=ROOT, env=env, check=True)
                if name == dependency:
                    status = Path(str(target) + '.timing').read_text().split('\t')[0]
                    assert status == ('compiled' if variant == 0 else 'reused')
                    if variant == 0:
                        dependency_bytes = target.read_bytes()
                    else:
                        fresh = output / (abi + '-fresh.o')
                        run(*command, '-c', str(output / name), '-o', str(fresh))
                        assert target.read_bytes() == fresh.read_bytes() == dependency_bytes
                objects.append(str(target))
            run(str(compiler), '-Os', '-flto=thin', '-fPIC', '-shared',
                '-Wl,--no-undefined,--thinlto-jobs=1', *link_flags, *objects,
                str(COMPILER / 'tools/native-units-runtime.c'),
                '-o', str(output / (abi + '.so')))
            if backend_reuse:
                current = {path.name for path in backend.glob('llvmcache-*')}
                new = current - backend_entries
                backend_misses.append(len(new))
                prefix = 'fn_zxu_' + dependency[len('module-'):-len('.ll')] + '_'
                dependency_backends = []
                for name in new:
                    symbols = subprocess.check_output(
                        [str(toolchain / 'llvm-nm'), '--defined-only', str(backend / name)],
                        text=True)
                    if prefix in symbols:
                        dependency_backends.append(name)
                assert bool(dependency_backends) == (variant == 0), dependency_backends
                backend_entries = current
        if backend_reuse:
            # An edit reaches its own module and the tables, never the modules that
            # inline a runtime function reading those tables.
            assert backend_misses == [6, 2, 0], backend_misses
            print(f'PASS {abi}: dependency backend preserved; cold/edit/warm new entries 6/2/0')
        print(f'PASS {abi}: production cache hit equals fresh bitcode; full optimized shared link')


def types(parameters):
    """The type of each parameter, without its name and attributes."""
    return [item.split()[0] for item in parameters.split(',') if item.strip()]


def declarations_match(files):
    """A call into another unit has the type of the function there. WebAssembly ends a
    program at a call that differs, while other processors can hide it."""
    text = '\n'.join(file.read_text() for file in files)
    signature = r'%s hidden (\S+) @(\w+)\(([^)]*)\)'
    defined = {name: (result, types(parameters)) for result, name, parameters in
               re.findall(signature % 'define', text)}
    checked = 0
    for result, name, parameters in re.findall(signature % 'declare', text):
        if name in defined:
            assert (result, types(parameters)) == defined[name], (name, parameters, defined[name])
            checked += 1
    return checked


def main():
    os.environ.update(ZIRAN_BUILD_JOBS='1', ZIRAN_BUILD_TIMINGS='1')
    cc = shutil.which('clang-19')
    assert cc, 'Clang 19 required for native-unit correctness checks'
    with tempfile.TemporaryDirectory() as temporary:
        work = Path(temporary)
        emitter = work / 'emitter'
        run(ROOT / 'tests/standalone-cc', '-std=gnu11', '-O2', '-ffunction-sections', '-fdata-sections',
            str(COMPILER / 'tools/native-units.c'), '-Wl,--gc-sections', '-lm', '-o', str(emitter))
        for mode in ('scalar', 'typed', 'direct', 'large-args', 'regions', 'duplicates'):
            units = []
            outputs = []
            llvm_cache = work / ('llvm-' + mode)
            for variant in range(3 if mode != 'duplicates' else 2):
                output = work / (mode + str(variant))
                output.mkdir()
                run(str(emitter), str(output), str(variant), mode)
                files = (output / 'units.list').read_text().splitlines()
                assert files[0] == 'app.ll' and len(files) == (5 if variant == 0 else 7)
                assert len(set(files)) == len(files), 'module output filename collision'
                assert not list(output.glob('*.emit')), 'emission intermediate left behind'
                matching = declarations_match([output / name for name in files])
                assert matching or mode == 'duplicates', mode
                sizes = ir_size.inspect_units(output)
                assert sizes['units'] == len(files) and sizes['functions'] > 0
                assert sizes['maximum_function']['file'] != str(output / 'app.ll')
                assert sizes['maximum_block']['file'] != str(output / 'app.ll')
                if mode == 'regions' and b'@zx_region_u_' in b''.join(
                        (output / name).read_bytes() for name in files):
                    assert sizes['maximum_function']['lines'] < 2304, sizes
                    assert sizes['maximum_block']['lines'] < 2304, sizes
                if mode == 'large-args':
                    text = b''.join((output / name).read_bytes() for name in files)
                    if b'@zx_shared_arguments(' in text:
                        assert sizes['maximum_function']['lines'] < 2304, sizes
                        assert sizes['maximum_block']['lines'] < 2304, sizes
                units.append({name: (output / name).read_bytes() for name in files})
                outputs.append(output)
                for name in files:
                    run(cc, '-Os', '-flto=thin', '-Wno-override-module', '-c',
                        str(output / name), '-o', str(output / (name + '.o')))
                if variant < 3:
                    executable = output / 'program'
                    run(cc, '-Os', '-flto=thin', '-fuse-ld=lld', '-Wl,--gc-sections',
                        *[str(output / (name + '.o')) for name in files],
                        str(COMPILER / 'tools/native-units-runtime.c'), '-o', str(executable))
                    run(str(executable), str(variant), mode)
                    stream = io.StringIO()
                    with redirect_stderr(stream):
                        cache_helper.native_units(llvm_cache,
                            [[cc, '-Os', '-fPIC', '-Wno-override-module'], str(output), str(output / 'app.o')])
                    timing = stream.getvalue()
                    expected_hits = (sum(data == units[-2].get(name)
                                         for name, data in units[-1].items())
                                     if variant else 0)
                    assert f'reused={expected_hits}' in timing, timing
                    run(cc, '-Os', str(output / 'app.o'),
                        str(COMPILER / 'tools/native-units-runtime.c'), '-o', str(executable))
                    run(str(executable), str(variant), mode)
                    if mode == 'scalar' and variant == 0:
                        plan = [[cc, '-Os', '-fPIC', '-Wno-override-module'],
                                str(output), str(output / 'app.o')]

                        def cached_build(arguments, expected_hits, link_hit=None):
                            stream = io.StringIO()
                            with redirect_stderr(stream):
                                cache_helper.native_units(llvm_cache, arguments)
                            if expected_hits is not None:
                                assert f'reused={expected_hits}' in stream.getvalue(), stream.getvalue()

                            if link_hit is not None:
                                assert f'link_reused={link_hit}' in stream.getvalue(), stream.getvalue()

                        linked = output / 'app.o'
                        original = linked.read_bytes()
                        linked.write_bytes(b'edited output')
                        cached_build(plan, len(files), 1)
                        assert linked.read_bytes() == original
                        combined = llvm_cache / 'linked.o'
                        # A new worker budget must hit the same link. Force a fresh
                        # link under that budget too, then compare the object bytes.
                        with patch.dict(os.environ, ZIRAN_BUILD_JOBS='2'):
                            cached_build(plan, len(files), 1)
                            assert linked.read_bytes() == original
                            combined.write_bytes(b'corrupt link')
                            cached_build(plan, len(files), 0)
                            assert linked.read_bytes() == original
                        cached_build(plan, len(files), 1)
                        combined.with_name('linked.o.from').write_bytes(b'\xff')
                        cached_build(plan, len(files), 0)
                        cached_build(plan, len(files), 1)
                        (llvm_cache / 'app.o').write_bytes(b'corrupt bitcode')
                        cached_build(plan, len(files) - 1)
                        cached_build([[*plan[0], '-fno-unroll-loops'], *plan[1:]], 0, 0)
                        previous = (output / 'app.o').read_bytes()
                        binding = output / 'app.ll'
                        contents = binding.read_bytes()
                        try:
                            binding.write_bytes(b'invalid LLVM\n')
                            try:
                                cached_build(plan, None)
                            except subprocess.CalledProcessError:
                                pass
                            else:
                                raise AssertionError('invalid LLVM unexpectedly accepted')
                            assert (output / 'app.o').read_bytes() == previous
                        finally:
                            binding.write_bytes(contents)
                        cached_build(plan, None)
                        cached_build(plan, len(files), 1)
                        kept = {name for file in [*files, 'linked.ll'] for name in
                                (file[:-3] + '.o', file[:-3] + '.o.from')}
                        assert {path.name for path in llvm_cache.iterdir()} == kept | {'thinlto'}
                        print('PASS Linux cache: warm hits, corrupt-object repair, flag invalidation, '
                              'failed compile preserves the existing output')
            if mode == 'duplicates':
                continue
            unchanged = [name for name in units[0] if name != 'app.ll' and
                         units[0][name] == units[1].get(name)]
            assert len(unchanged) == 1, f'{mode}: dependency must reuse after image relocation'
            dependency = unchanged[0]
            assert units[1][dependency] != units[2][dependency], f'{mode}: changed code must invalidate'
            assert units[0]['app.ll'] != units[1]['app.ll'], 'image binding unit must change'
            assert b'ZX-module-' in units[0][dependency]
            assert b'external hidden constant' in units[0][dependency]
            if mode == 'typed':
                assert b'@zx_tu_' in units[0][dependency]
                assert b'@zx_module_u_' in units[0][dependency]
            elif mode == 'regions':
                assert (b'@zx_region_u_' in units[0][dependency] or
                        b'@zx_init_u_' in units[0][dependency])
            print(f'PASS {mode}: immutable dependency, relocated bindings, code invalidation')
            android_units(work, outputs[:2], dependency)
        # Frontend bitcode hits alone do not establish incremental native builds.
        # An app constant edit must preserve dependency ThinLTO backend entries.
        output = work / 'app-only-edit'
        output.mkdir()
        backend_cache = work / 'app-only-cache'
        previous_backend = set()
        backend_misses = []
        for variant in (0, 3, 3):
            run(str(emitter), str(output), str(variant), 'scalar')
            with redirect_stderr(io.StringIO()):
                cache_helper.native_units(backend_cache,
                    [[cc, '-Os', '-fPIC', '-Wno-override-module'],
                     str(output), str(output / 'app.o')])
            current_backend = {path.name for path in
                               backend_cache.glob('thinlto/llvmcache-*')}
            backend_misses.append(len(current_backend - previous_backend))
            assert len(current_backend) == 5, 'the code of an older version is still there'
            previous_backend = current_backend
            executable = output / 'program'
            run(cc, '-Os', str(output / 'app.o'),
                str(COMPILER / 'tools/native-units-runtime.c'), '-o', str(executable))
            run(str(executable), str(variant), 'scalar')
        assert backend_misses == [5, 2, 0], backend_misses
        print('PASS ThinLTO backend reuse: cold 5, app-only edit 2, unchanged 0 new entries')
        android_outputs = []
        for variant in (0, 3):
            directory = work / ('android-app-edit-' + str(variant))
            directory.mkdir()
            run(str(emitter), str(directory), str(variant), 'scalar')
            android_outputs.append(directory)
        dependency = next(name for name in
                          (android_outputs[0] / 'units.list').read_text().splitlines()
                          if name.startswith('module-') and
                          (android_outputs[0] / name).read_bytes() ==
                          (android_outputs[1] / name).read_bytes())
        android_units(work, [*android_outputs, android_outputs[1]], dependency,
                      backend_reuse=True)
        print('PASS native units: dependency byte identity after app edits and image relocation; '
              'dependency-code invalidation; full ThinLTO links')


if __name__ == '__main__':
    main()
