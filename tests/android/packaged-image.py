#!/usr/bin/env python3
"""Packaged portable-host check; --execution aot is the explicit AOT binding gate."""
from pathlib import Path
import argparse
import os
import re
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*args, success=True):
    result = subprocess.run([str(arg) for arg in args], cwd=ROOT,
                            capture_output=True, text=True, timeout=180)
    assert (result.returncode == 0) == success, (
        args, result.returncode, result.stdout[-3000:], result.stderr[-3000:])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ndk', type=Path, help='Also compile the complete host with this NDK')
    parser.add_argument('--execution', choices=('runner', 'aot'), default='runner',
                        help='App execution mode; AOT explicitly checks LLVM bindings')
    args = parser.parse_args()
    host = (ROOT / 'src/platform/android/zx_host.c').read_text()
    helper = re.search(r'static AAsset \*packaged_image;.*?static void load_packaged_image\(.*?\n}',
                       host, re.S).group()
    assert 'AAsset_read' not in helper and 'malloc(' not in helper
    assert 'trusted' not in helper
    with tempfile.TemporaryDirectory(prefix='ziran-packaged-image-') as scratch:
        work = Path(scratch)
        (work / 'packaged-image-helper.h').write_text(helper)
        source = work / 'probe.ts'
        source.write_text('export function probe(): number { return 43; }\n')
        image, ir, obj, consumer = (work / name for name in
                                   ('probe.zx', 'probe.ll', 'probe.o', 'consumer'))
        run('build/ziran-compile', 'build', source, '-o', image)
        native_inputs = []
        defines = ['-DZIRAN_ANDROID_RUNNER', '-DZIRAN_ANDROID_APP_RUNNER']
        if args.execution == 'aot':
            run('build/ziran-compile', 'emit-native', image, '-o', ir)
            run(os.environ.get('CLANG', 'clang'), '-c', '-O1', ir, '-o', obj)
            native_inputs = ['src/zx/compiled.c', obj]
            defines = ['-DZIRAN_NATIVE']
        run(os.environ.get('CC', 'cc'), '-std=gnu11', '-O1', '-Isrc', '-Isrc/zx',
            '-I' + str(work), *defines, 'tests/android/packaged-image.c',
            'src/zx/context.c', *native_inputs, 'build/libzx.a', '-lm', '-o', consumer)
        print(run(consumer, image, 'valid').stdout.strip())
        for mode in ('missing', 'short', 'large', 'null'):
            result = run(consumer, image, mode, success=False)
            assert 'ZX asset' in result.stderr or 'app.zx asset' in result.stderr
        data = image.read_bytes()
        # Append a MIME text and blob without changing existing table indices.
        # Its payload must stay readable until the runtime closes the asset.
        resources = int(run(consumer, image, 'layout').stdout)
        texts = struct.unpack_from('<I', data, 16)[0]
        at = 20
        for _ in range(texts):
            tagged = struct.unpack_from('<I', data, at)[0]
            size = (tagged >> 1) * (2 if tagged & 1 else 1)
            at += 4 + ((size + 3) & ~3)
        assert struct.unpack_from('<I', data, at)[0] == 0
        mime = b'application/octet-stream'
        text = struct.pack('<I', len(mime) << 1) + mime
        text += bytes((-len(text)) % 4)
        blob = struct.pack('<II', 1, 5) + b'asset' + bytes(3)
        resource = struct.pack('<III', 1, texts, 0)
        augmented = (data[:16] + struct.pack('<I', texts + 1) + data[20:at] +
                     text + blob + data[at + 4:resources] + resource + data[resources + 4:])
        augmented = augmented[:8] + struct.pack('<I', len(augmented)) + augmented[12:]
        resource_image = work / 'resource.zx'
        resource_image.write_bytes(augmented)
        run(consumer, resource_image, 'resource')
        # Corrupt an instruction in the non-initializer probe body. Finding
        # the constant 43's wire instruction keeps this independent of tables.
        literal = struct.pack('<d', 43.0)
        offset = data.index(literal)
        # The immediate belongs to a const.f64 frame. Corrupt its
        # opcode, preserving all framing and keeping it on the cold path.
        header = offset - 4
        bad = bytearray(data)
        bad[header] = 255
        broken = work / 'cold-invalid.zx'
        broken.write_bytes(bad)
        # A body is checked before its first call: the image loads, and calling
        # the damaged function stops with the error.
        run(consumer, broken, 'load')
        result = run(consumer, broken, 'valid', success=False)
        assert 'ZX01' in result.stderr
        for name, offset, value in (('magic', 0, 0), ('revision', 4, 99),
                                    ('length', 8, len(data) + 4), ('flags', 12, 1)):
            broken.write_bytes(data[:offset] + struct.pack('<I', value) + data[offset + 4:])
            result = run(consumer, broken, 'valid', success=False)
            assert 'ZX01' in result.stderr
        print('PASS packaged failures: missing/short/oversize/null buffer, malformed headers; cold body at its first call')
        print('PASS resource payload and MIME stay readable until the runtime closes the asset')
        if args.ndk:
            tools = args.ndk / 'toolchains/llvm/prebuilt/linux-x86_64/bin'
            for target in ('aarch64-linux-android21', 'armv7a-linux-androideabi21'):
                for mode, defines in (
                        ('packaged', ['-DZIRAN_NATIVE']),
                        ('timed', ['-DZIRAN_NATIVE', '-DZIRAN_ANDROID_STARTUP_TIMING=1']),
                        ('app-runner', ['-DZIRAN_ANDROID_RUNNER', '-DZIRAN_ANDROID_APP_RUNNER']),
                        ('runner', ['-DZIRAN_ANDROID_RUNNER', '-DZIRAN_ANDROID_STARTUP_TIMING=1'])):
                    native = work / (target + '-' + mode + '.o')
                    run(tools / (target + '-clang'), '-std=gnu11', '-O1',
                        '-Isrc', '-Isrc/zx', '-Imodules/host', *defines,
                        '-c', 'src/platform/android/zx_host.c', '-o', native)
                    symbols = run(tools / 'llvm-nm', '-u', native).stdout
                    assert ('__android_log_print' in symbols) == (mode == 'timed')
                    assert ('clock_gettime' in symbols) == (mode == 'timed')
                    assert ('zx_native_bind' in symbols) == (mode in ('packaged', 'timed'))
                    assert ('AAsset_getBuffer' in symbols) == (mode != 'runner')
            print('PASS NDK API 21 ARM64/ARMv7: packaged, timed, app/document runner objects')


if __name__ == '__main__':
    main()
