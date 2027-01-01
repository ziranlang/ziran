"""Exercise Windows tools under Wine or on Windows, using a real Windows GCC."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import itertools
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from app import CONSOLE, WINDOW, run_app_tests, subsystem
from objects import run_object_tests
from providers import run_link_option_tests, run_provider_tests

ROOT = Path(__file__).resolve().parents[2]

CONTRACTS = {
    'files_test': ['tests/windows/files.c', 'src/platform/files.c',
                   'src/platform/windows/files.c', 'src/platform/windows/process.c',
                   'src/platform/windows/host.c'],
    'process_test': ['tests/windows/process.c', 'src/platform/files.c',
                     'src/platform/windows/files.c', 'src/platform/windows/process.c',
                     'src/platform/windows/host.c'],
    'media_test': ['tests/windows/media.c', 'src/platform/windows/host.c'],
    'cursors_test': ['tests/windows/cursors.c'],
}
CONTRACT_LIBS = ['-lshell32', '-lbcrypt', '-ladvapi32', '-lgdi32']

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', default=os.getenv('ZIRAN_WINDOWS_NATIVE_CC', 'gcc.exe'),
                        help='Windows-native GCC executable, also when testing under Wine')
    parser.add_argument('--clang', default=os.getenv('ZIRAN_CLANG', 'clang.exe'),
                        help='Windows-native Clang for LLVM IR compilation')
    parser.add_argument('--build-dir', type=Path, default=ROOT / 'build',
                        help='directory holding the Windows ziran-compile.exe and ziran-run.exe')
    subset = parser.add_mutually_exclusive_group()
    subset.add_argument('--contracts', action='store_true',
                        help='only build and run the platform contract test binaries')
    subset.add_argument('--app', action='store_true',
                        help='only check Windows app builds, renderer selection and packaging')
    args = parser.parse_args()
    sys.stdout.reconfigure(encoding='utf-8')
    wine = os.name != 'nt'
    if not args.contracts:
        for name in ('ziran-compile.exe', 'ziran-run.exe', 'ziran-runw.exe'):
            if not (args.build_dir / name).is_file():
                parser.error(f'Build {name} with make windows first')
    if wine and not shutil.which('wine'):
        parser.error('Wine is required on non-Windows hosts')

    def work_folders():
        return {folder.name for folder in (ROOT / 'build/work-windows').glob('build-*')}

    before = work_folders()
    with tempfile.TemporaryDirectory(prefix='ziran-windows-') as scratch:
        work = Path(scratch)
        env = dict(os.environ)
        for name in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS',
                     'ZIRAN_RUN_CONFIG', 'ZIRAN_RUN_CONFIG_FD', 'BUILD_DIR',
                     'NoDefaultCurrentDirectoryInExePath'):
            env.pop(name, None)
        env['HARMONY_DESKTOP_RECOVERY'] = '0'
        if wine:
            env.update(WINEPREFIX=str(work / 'wine'), WINEARCH='win64', WINEDEBUG='-all')

        def path(value):
            value = Path(value).resolve()
            return 'Z:' + value.as_posix() if wine else str(value)

        cc = path(args.cc) if Path(args.cc).is_file() else args.cc
        env['CC'] = cc
        env['ZIRAN_CLANG'] = path(args.clang) if Path(args.clang).is_file() else args.clang
        env['ZIRAN_ROOT'] = path(ROOT)
        # The compiler's run command spawns the runner beside ZIRAN_ROOT's
        # build directory; keep that inside the selected build directory.
        env['BUILD_DIR'] = path(args.build_dir)
        env['XDG_CACHE_HOME'] = path(work / 'cache')
        for key in ('LOCALAPPDATA', 'APPDATA'):
            directory = work / key.lower()
            directory.mkdir()
            env[key] = path(directory)

        file_seq = itertools.count()

        def capture(exe, *items, input=None, extra=None, cwd=None,
                    timeout=240):
            # A Wine service (explorer.exe /desktop) starts with the first
            # graphical process in a prefix and inherits that process's pipe
            # handles; it never closes them, so pipe EOF never arrives. Wine
            # children therefore capture through files, as gui.py does.
            command = (['wine'] if wine else []) + [str(exe), *map(str, items)]
            # None removes a variable.
            environment = {name: value for name, value in (env | (extra or {})).items()
                           if value is not None}
            if not wine:
                result = subprocess.run(command, cwd=cwd or work,
                                        env=environment, input=input,
                                        stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE, timeout=timeout)
                return command, result.returncode, result.stdout, result.stderr
            seq = next(file_seq)
            out_path = work / f'capture-{seq}.out'
            err_path = work / f'capture-{seq}.err'
            with open(out_path, 'wb') as out_file, \
                    open(err_path, 'wb') as err_file:
                result = subprocess.run(command, cwd=cwd or work,
                                        env=environment, input=input,
                                        stdout=out_file, stderr=err_file,
                                        timeout=timeout)
            return command, result.returncode, out_path.read_bytes(), \
                err_path.read_bytes()

        def run(exe, *items, input=None, success=True, extra=None, cwd=None):
            command, code, stdout, stderr = capture(exe, *items, input=input,
                                                    extra=extra, cwd=cwd)
            if (code == 0) != success:
                raise AssertionError(f'{command[:3]}: exit {code}\n'
                                     f'{stdout[-2000:]!r}\n{stderr[-2000:]!r}')
            return stdout.decode('utf-8').replace('\r\n', '\n')

        compiler, runner = (args.build_dir / name for name in
                            ('ziran-compile.exe', 'ziran-run.exe'))
        session = None
        try:
            if wine:
                # Keep the private Wine session alive between short commands.
                # The shell exits on EOF when we close its input or the suite dies.
                session = subprocess.Popen(['wine', 'cmd', '/q'], cwd=work, env=env,
                                           stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                                           stderr=subprocess.DEVNULL)
                # Let Wine start services without inheriting a test output pipe.
                subprocess.run(['wine', str(compiler), '--help'], cwd=work, env=env,
                               stdout=subprocess.DEVNULL, check=True, timeout=240)
            else:
                run(compiler, '--help')
            run(cc, '--version')

            def run_contract_tests():
                # GCC ld cannot write into Unicode paths, so every contract
                # binary builds in the ASCII work directory and then moves to
                # a Unicode directory that also becomes its working directory.
                contracts = work / 'space Ω contracts'
                contracts.mkdir()
                for name, sources in CONTRACTS.items():
                    binary = work / f'{name}.exe'
                    run(cc, '-std=gnu11', '-Wall', '-Wextra', '-I' + path(ROOT / 'src'),
                        '-iquote', path(ROOT / 'src/zx'), '-o', path(binary), *(path(ROOT / s) for s in sources),
                        *CONTRACT_LIBS)
                    placed = contracts / binary.name
                    shutil.copyfile(binary, placed)
                    extra = {}
                    if wine and name == 'files_test':
                        # Wine may follow Unix links without a reparse attribute.
                        target = contracts / 'child-target'
                        target.mkdir()
                        (target / 'real').write_bytes(b'fixture')
                        (target / 'alias').symlink_to('real')
                        (contracts / 'child-alias').symlink_to('child-target')
                        extra['ZIRAN_TEST_LINK_FIXTURE'] = '1'
                    output = run(placed, cwd=contracts, extra=extra)
                    print(output, end='')
                    assert output.endswith('PASSED\n') and 'FAILURES' not in output, output
                print('Windows platform contract tests passed')

            if args.app:
                run_app_tests(ROOT, args.build_dir, work, path, capture, wine, args.cc, args.clang)
                return
            if args.contracts:
                run_contract_tests()
                return
            source_dir = work / 'space Ω 世界'
            source_dir.mkdir()
            source = source_dir / 'main.ts'
            source.write_text('import { print } from "ziran";\nimport {base} from "./dependency";\n'
                              'export function answer(n: number): number { return base + n; }\n'
                              'print("Windows Ω 世界");\n', encoding='utf-8')
            (source_dir / 'dependency.ts').write_text('export const base = 40;\n')
            image = source_dir / 'main.zx'
            run(compiler, 'check', path(source))
            run(compiler, 'build', path(source), '-o', path(image))
            assert image.is_file() and (source_dir / 'main.zx.d.ts').is_file()
            observed = run(runner, '--call', 'answer', '[2]', path(image))
            assert observed.splitlines() == ['Windows Ω 世界', '42'], observed
            assert run(runner, path(image)).strip() == 'Windows Ω 世界'
            # Explorer opens .zx files with the same runner marked for the GUI
            # subsystem. It has no console, but a caller's pipes and files work.
            windowless = args.build_dir / 'ziran-runw.exe'
            assert (subsystem(runner), subsystem(windowless)) == (CONSOLE, WINDOW)
            plain, marked = runner.read_bytes(), windowless.read_bytes()
            assert len(plain) == len(marked)
            assert sum(a != b for a, b in zip(plain, marked)) == 1
            assert run(windowless, path(image)).strip() == 'Windows Ω 世界'
            observed = run(windowless, '--call', 'answer', '[2]', path(image))
            assert observed.splitlines() == ['Windows Ω 世界', '42'], observed
            assert run(compiler, 'run', path(source)).strip() == 'Windows Ω 世界'
            # The scalar data host persists strings and 32-bit integers in a
            # SQLite store under the profile's AppData, across runner
            # processes. Wine pins APPDATA to the prefix's profile, so the
            # suite reads the store there. On Windows it has a folder of its own.
            store = source_dir / 'store.ts'
            store.write_text(
                'import {readData, writeData} from "ziran";\n'
                'export function put(namespace: string, key: string, '
                'value: string): void {\n'
                '  writeData(namespace, key, value);\n'
                '}\n'
                'export function putCount(namespace: string, key: string, '
                'value: number): void {\n'
                '  writeData(namespace, key, value);\n'
                '}\n'
                'export function get(namespace: string, key: string, '
                'fallback: string): string {\n'
                '  return readData(namespace, key, fallback);\n'
                '}\n'
                'export function getCount(namespace: string, key: string, '
                'fallback: number): number {\n'
                '  return readData(namespace, key, fallback);\n'
                '}\n', encoding='utf-8')
            store_image = source_dir / 'store.zx'
            run(compiler, 'check', path(store))
            run(compiler, 'build', path(store), '-o', path(store_image))
            run(runner, '--call', 'put', '["suite", "name", "Windows Ω 世界"]',
                path(store_image))
            assert run(runner, '--call', 'get',
                       '["suite", "name", "absent"]',
                       path(store_image)).strip() == '"Windows Ω 世界"'
            assert run(runner, '--call', 'get',
                       '["suite", "absent", "fallback"]',
                       path(store_image)).strip() == '"fallback"'
            run(runner, '--call', 'putCount',
                '["suite", "count", 2147483647]', path(store_image))
            assert json.loads(run(runner, '--call', 'getCount',
                                  '["suite", "count", 0]',
                                  path(store_image))) == 2147483647
            run(runner, '--call', 'putCount',
                '["suite", "count", 2147483648]', path(store_image),
                success=False)
            # Namespaces name directories: path separators and dots-only
            # segments fail with a named error instead of touching disk.
            run(runner, '--call', 'put', '["suite Ω", "name", "value"]',
                path(store_image), success=False)
            stores = list((work / 'wine' / 'drive_c' / 'users').glob(
                '*/AppData/Roaming/ziran/suite/data.db')
                if wine else (work / 'appdata').glob('ziran/suite/data.db'))
            assert len(stores) == 1, stores
            run(compiler, 'inspect', '-', input=image.read_bytes())
            generated = source_dir / 'main.ll'
            run(compiler, 'emit-native', path(image), '-o', path(generated))
            assert b'@zx_bodies = ' in generated.read_bytes()
            assert run(compiler, 'emit-native', '-', input=image.read_bytes()) == \
                generated.read_bytes().decode('utf-8')
            digest = hashlib.sha256(image.read_bytes()).digest()
            run(compiler, 'emit-native', path(image), '-o', path(image), success=False)
            assert hashlib.sha256(image.read_bytes()).digest() == digest
            # Binary stdout/stdin must round-trip without Windows text translation.
            _, _, encoded, _ = capture(compiler, 'encode', path(source),
                                       cwd=work, timeout=120)
            assert encoded == image.read_bytes()
            run(compiler, 'inspect', '-', input=encoded)
            bad = source_dir / 'bad.ts'
            bad.write_text('const invalid: number = "text";\n')
            run(compiler, 'check', path(bad), success=False)
            invalid = source_dir / 'bad.zx'
            invalid.write_bytes(b'not a ZX image\r\n\x1a\0')
            run(runner, path(invalid), success=False)
            run(windowless, path(invalid), success=False)
            # A double click has no console: a fatal error ends in a box, on a
            # desktop of its own here. The pipes above never get one.
            if not wine:
                from errorbox import run_error_box_tests
                run_error_box_tests(args.build_dir, work, cc, path, env, wine)
                # Menus are checked on Windows only, with keys posted to them.
                from menu import run_menu_tests
                run_menu_tests(compiler, args.build_dir, work, cc, path, run)
            # Both invocations use a Windows compiler, not the Linux cross compiler.
            native = source_dir / 'native.exe'
            run(compiler, 'build', path(source), '--target', 'native', '-o', path(native))
            assert native.read_bytes()[:2] == b'MZ'
            assert run(native).strip() == 'Windows Ω 世界'
            with ThreadPoolExecutor(max_workers=2) as pool:
                futures = [pool.submit(run, compiler, 'encode', path(source), '-o',
                                       path(source_dir / f'parallel-{i}.zx')) for i in range(2)]
                for future in futures:
                    future.result()
            assert all((source_dir / f'parallel-{i}.zx').read_bytes() == encoded for i in range(2))
            package = source_dir / 'package'
            run(compiler, 'package', path(source), '-o', path(package))
            # The package manifest declares relocatable image and provider paths.
            manifests = [item for item in package.glob('*.json')
                         if isinstance(json.loads(item.read_text()), dict)
                         and 'image' in json.loads(item.read_text())]
            assert len(manifests) == 1, list(package.iterdir())
            moved = work / 'moved package 世界'
            package.rename(moved)
            config = moved / manifests[0].name
            packaged_runner = moved / 'ziran-run.exe'
            assert run(packaged_runner, '--config', path(config)).strip() == 'Windows Ω 世界'
            run_object_tests(ROOT, work, path, capture, cc)
            run_app_tests(ROOT, args.build_dir, work, path, capture, wine, args.cc, args.clang)
            run_provider_tests(ROOT, args.build_dir, work, path, run, cc, image)
            run_link_option_tests(ROOT, args.build_dir, work, path, run, cc)
            run_contract_tests()
            # Also builds that end with an error take their work folder away.
            left = work_folders() - before
            assert not left, left
            print('Windows CLI: check, imports, declarations, encode, inspect, LLVM emission, run, '
                  'native GCC, kept objects, three-file app, parallel compilation, relocated package, Unicode and errors passed')
        finally:
            if session is not None:
                session.stdin.close()
                subprocess.run(['wineserver', '-k'], env=env, check=False,
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, timeout=30)
                session.wait(timeout=30)


if __name__ == '__main__':
    main()
