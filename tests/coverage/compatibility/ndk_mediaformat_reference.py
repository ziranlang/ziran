"""Link the media format reference and run the guest checks or the physical Moto."""

import argparse
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_mediaformat as probe
from ndk_mediaformat_cases import KEYS
import ndk_targets as targets


LIBRARY = '/system/lib/libmediandk.so'
NDK_FILES = {
    'include/media/NdkMediaFormat.h': '05e4db2f7a343295a20a4a6d681646b1f18330ba17b15687595418cc37a71935',
    'include/media/NdkMediaError.h': '385e751ec4030d2206ea803b4101f177e8ddcf23cae62d87b4986683724d90cf',
    'lib/arm-linux-androideabi/28/libmediandk.so': '1b5d9a42f1c2940e937d0696843ddacdd8d17a2a47626dcd47b8d316f9297acd',
}
SYSTEM_API_28 = 'cab34ff6bf65ee4abf84c6a2287999a581752129c87ebf2511d55d7b59498b00'
REFERENCE_INPUTS = {**NDK_FILES, LIBRARY: SYSTEM_API_28}


HELPERS = {'AMediaFormat_delete'}


def device_program():
    return checked_program(probe, HELPERS)


def checked_program(probe, helpers):
    # Data exports are slots in libmediandk. Their string literals may live
    # elsewhere, so check the address of each slot before dereferencing it.
    preflight = ['#include <dlfcn.h>', '''static int from_system(const void *address) {
        Dl_info info;
        return dladdr(address, &info) && info.dli_fname &&
               !strcmp(info.dli_fname, "/system/lib/libmediandk.so");
    }''', 'int main(void) {']
    for name in sorted(set(probe.groups()) | helpers):
        preflight.append(f'    if (!from_system((const void *)&{name})) return 81;')
    body = probe.program()
    if body.count('int main(void) {') != 1:
        raise ValueError('Missing media format entry point')
    return body.replace('int main(void) {', '\n'.join(preflight))


def check_symbols(relocations, imports, probe=probe, helpers=HELPERS, slots=KEYS.keys()):
    # Address checks also cause relocations. Only count real calls as functions.
    branches = {'R_ARM_CALL', 'R_ARM_JUMP24', 'R_ARM_THM_CALL', 'R_ARM_THM_JUMP24'}
    prefix = ('AMediaFormat_', 'AMEDIAFORMAT_KEY_', 'AMediaExtractor_', 'AMediaDataSource_',
              'AMediaCodec_', 'AMediaCodecActionCode_')
    refs = [(fields[2], fields[4]) for fields in map(str.split, relocations.splitlines())
            if len(fields) >= 5 and fields[4].startswith(prefix)]
    calls = {name for kind, name in refs if kind in branches}
    keys = {name for kind, name in refs if kind == 'R_ARM_GOT_PREL' and name.startswith(prefix[1])}
    linked = {s.split('@')[0] for s in imports.splitlines() if s.startswith(prefix)}
    expected = set(probe.groups()) | helpers
    if calls != expected - slots or keys != slots or linked != expected:
        raise ValueError(f'Media imports or relocations differ: calls {sorted(calls ^ (expected - slots))}, '
                         f'keys {sorted(keys ^ slots)}, imports {sorted(linked ^ expected)}')


def build(tools, root, pin):
    return build_media(tools, root, pin, probe, NDK_FILES, HELPERS, KEYS.keys())


def build_media(tools, root, pin, probe, files, helpers, slots):
    for path, digest in files.items():
        if sha256((tools / 'sysroot/usr' / path).read_bytes()).hexdigest() != digest:
            raise ValueError(f'Changed NDK input: {path}')
    inventory_names = {entry.split('@@')[0] for entry in pin['symbols']}
    missing = {f'{targets.ARM}/libmediandk.so:{name}' for name in probe.groups()} - inventory_names
    if missing:
        raise ValueError(f'Absent from pinned inventory: {sorted(missing)}')
    clang = [tools / 'bin/clang', '--target=armv7a-linux-androideabi28']
    stem = probe.__name__.removeprefix('ndk_')
    source, obj, exe = (root / f'{stem}{ext}' for ext in ('.c', '.o', ''))
    source.write_text(checked_program(probe, helpers))
    subprocess.run([*clang, '-O2', '-std=c99', '-fPIC', '-fno-builtin', '-c', source, '-o', obj], check=True)
    subprocess.run([*clang, '-pie', obj, '-lmediandk', '-ldl', '-o', exe], check=True)
    readelf = tools / 'bin/llvm-readelf'
    check_symbols(subprocess.check_output([readelf, '-rW', obj], text=True),
                  subprocess.check_output([tools / 'bin/llvm-nm', '-D', '--undefined-only',
                                           '--format=just-symbols', exe], text=True), probe, helpers, slots)
    elf = subprocess.check_output([readelf, '-l', '-d', exe], text=True)
    if '/system/bin/linker]' not in elf or 'Shared library: [libmediandk.so]' not in elf:
        raise ValueError('Expected an ARMv7 Android media NDK reference')
    return exe


def validate(text):
    results = probe.parse(text)
    failures = [(name, label) for name, cases in probe.groups().items()
                for label, ok in zip(cases, results[name], strict=True) if not ok]
    if failures:
        raise ValueError(f'Media format checks failed: {failures}')
    return sum(map(len, results.values()))


def toolchain(pin):
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    return sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--moto', action='store_true', help='only run the physical API 28 reference')
    args = parser.parse_args()
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-mediaformat-') as scratch:
        root = Path(scratch)
        exe = build(toolchain(pin), root, pin)
        if args.moto:
            outputs, _, device = targets.moto_runs(exe, 0)
            if device['api'] != 28:
                raise ValueError('Expected Android API 28')
            print(device['model'], len(probe.groups()), 'exports,', validate(outputs[targets.ARM]), 'checks')
            return
        print(targets.ARM, 'API 28 linked only', flush=True)
        src, image, binary = (root / f'calls{ext}' for ext in ('.c', '.zx', ''))
        src.write_text(probe.program())
        behavior.command(behavior.COMPILER, 'source', src, '-o', image)
        behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', binary)
        for label, command in [('zx', [behavior.RUNNER, image]), ('native', [binary]),
                               ('portable', ['node', behavior.ROOT / 'tests/coverage/portable.ts', image])]:
            text = subprocess.check_output(command, text=True, timeout=30, cwd=behavior.ROOT)
            print(label, validate(text), 'checks', flush=True)


if __name__ == '__main__':
    main()
