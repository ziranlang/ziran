"""Run the same black-box PDF assertions on a physical Moto or the Wasm build."""
import argparse
import fcntl
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from run import HERE, MODULE, ROOT, measure


def exercise(command):
    # Keep one process alive. Raster bytes are binary, so consume the exact
    # advertised lengths before checking the record terminator.
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as proc:
        def invoke(first, second, data):
            proc.stdin.write(f'{first} {second} {len(data)}\n'.encode() + data)
            proc.stdin.flush()
            line = proc.stdout.readline()
            if first == '--inspect':
                parts = []
                while line and line != b'\n':
                    parts.append(line)
                    line = proc.stdout.readline()
                result = b''.join(parts)
            elif line == b'rejected\n':
                result = b'rejected'
            else:
                _, _, _, width, height, length = map(int, line.split())
                result = line + proc.stdout.read(length) + proc.stdout.readline() + proc.stdout.read(3 * width * height)
                assert proc.stdout.readline() == b'\n'
            assert proc.stdout.readline() == b'END\n', (first, second)
            return result
        try:
            results = measure(invoke)
            proc.stdin.write(b'end\n')
            proc.stdin.flush()
            assert proc.wait(timeout=20) == 0
        finally:
            if proc.poll() is None:
                proc.kill()
    failures = [r for r in results if r['status'] != 'pass']
    for r in failures[:10]:
        print(r['id'], r['detail'])
    print(f'{len(results)-len(failures)}/{len(results)} checks passed on {args.target}')
    assert not failures


def android(tmp, common):
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    ndk = sdk / 'ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin'
    prefix = Path(os.environ.get('ZIRAN_ANDROID_DEPS', ROOT / 'build/android-deps')) / 'armeabi-v7a'
    binary = tmp / 'probe'
    subprocess.run([ndk / 'armv7a-linux-androideabi21-clang', *common, '-I', prefix / 'include/cairo',
                    '-L', prefix / 'lib', '-lcairo', '-lpixman-1', '-lpng16', '-lz', '-lm', '-o', binary], check=True)
    adb = ['adb', '-s', 'ZE2223BQZT']
    with (Path.home() / '.cache/harmony/moto.lock').open('a') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        assert subprocess.check_output([*adb, 'get-serialno']).strip() == b'ZE2223BQZT'
        remote = '/data/local/tmp/ziran-pdf-' + tmp.name
        try:
            subprocess.run([*adb, 'push', binary, remote], check=True)
            subprocess.run([*adb, 'shell', 'chmod', '700', remote], check=True)
            exercise([*adb, 'shell', '-T', remote, '--batch'])
        finally:
            subprocess.run([*adb, 'shell', 'rm', remote], check=True)


def wasm(tmp, common):
    emcc = os.environ.get('EMCC') or shutil.which('emcc') or str(Path.home() / 'emsdk/upstream/emscripten/emcc')
    cairo = Path(subprocess.check_output(['sh', ROOT / 'tools/web/cairo.sh', emcc, 'emscripten'], text=True).strip())
    output = tmp / 'probe.js'
    subprocess.run([emcc, *common, '-I', cairo / 'include/cairo', '-L', cairo / 'lib', '-lcairo', '-lpixman-1',
                    '--use-port=libpng', '--use-port=freetype', '-sNODERAWFS=1', '-sALLOW_MEMORY_GROWTH=1',
                    '-sSTACK_SIZE=1048576', '-o', output], check=True)
    exercise(['node', output, '--batch'])


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('target', choices=['android', 'wasm'])
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as scratch:
        (android if args.target == 'android' else wasm)(Path(scratch), [
            '-std=c99', '-O1', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c'])
