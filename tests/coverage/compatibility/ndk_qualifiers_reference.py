"""Check libandroid resource qualifiers using a dynamically linked physical reference."""

import argparse
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_io
import ndk_qualifier_cases
import ndk_qualifiers as probe
import ndk_targets as targets


HEADER = '875ffbed98e906a67d0f654bc7131611fa3281b196b55041196694a8be1fabee'
LINK_API_28 = '7ac046a40e26abd4f0f6a51eb2b3c5521f2155ac4880c933c58f91044d2be481'


LIBRARY = '/system/lib/libandroid.so'
SYSTEM_API_28 = '167f9d982ae13d0027922c718d44ca7494c92dc1299a65991edbbf26903a7ad5'
REFERENCE_INPUTS = {'configuration.h': HEADER, 'API 28 link stub': LINK_API_28, LIBRARY: SYSTEM_API_28}


def device_program(probe=probe):
    # The sysroot library is only a link stub. Verify actual function addresses
    # in the running PIE before invoking the common, directly linked calls.
    start = 'int main(void) {'
    source = probe.program()
    if source.count(start) != 1:
        raise ValueError('Missing libandroid probe entry point')
    preflight = ['#include <dlfcn.h>', '''static int from_system(const void *address) {
        Dl_info info;
        return dladdr(address, &info) && info.dli_fname &&
               !strcmp(info.dli_fname, "/system/lib/libandroid.so");
    }''', start]
    for name in sorted(probe.groups()):
        preflight.append(f'    if (!from_system((const void *){name})) return 81;')
    return source.replace(start, '\n'.join(preflight))


def build(tools, root, pin):
    # Cleanup alone does not establish that a deallocation took place.
    return build_android(tools, root, pin, probe, 'configuration.h', HEADER,
                         'AConfiguration_', {'AConfiguration_delete'})


def build_android(tools, root, pin, probe, header, digest, prefix, cleanup):
    usr = tools / 'sysroot/usr'
    for path, expected in ((usr / 'include/android' / header, digest),
                           (usr / 'lib' / targets.ARM / '28/libandroid.so', LINK_API_28)):
        if sha256(path.read_bytes()).hexdigest() != expected:
            raise ValueError(f'NDK libandroid input changed: {path}')
    names = set(probe.groups())
    available = {entry.split('@@')[0] for entry in pin['symbols']}
    missing = {f'{targets.ARM}/libandroid.so:{symbol}' for symbol in names} - available
    if missing:
        raise ValueError(f'Absent from API 35 inventory: {sorted(missing)}')
    clang = [tools / 'bin/clang', '--target=armv7a-linux-androideabi28']
    name = probe.__name__.removeprefix('ndk_')
    source, obj, exe = (root / f'{name}{ext}' for ext in ('.c', '.o', ''))
    source.write_text(device_program(probe))
    subprocess.run([*clang, '-O2', '-std=c99', '-fPIC', '-fno-builtin', '-c', source, '-o', obj], check=True)
    subprocess.run([*clang, '-pie', obj, '-landroid', '-ldl', '-o', exe], check=True)
    # dladdr needs addresses of the functions. Require a branch relocation
    # as well so taking an address alone can never satisfy the call check.
    relocs = subprocess.check_output([tools / 'bin/llvm-readelf', '-rW', obj], text=True)
    calls = {fields[4] for fields in map(str.split, relocs.splitlines())
             if len(fields) >= 5 and fields[2] in ('R_ARM_CALL', 'R_ARM_JUMP24', 'R_ARM_THM_CALL',
                                                   'R_ARM_THM_JUMP24') and fields[4].startswith(prefix)}
    symbols = subprocess.check_output([tools / 'bin/llvm-nm', '-D', '--undefined-only',
                                       '--format=just-symbols', exe], text=True)
    imports = {s.split('@')[0] for s in symbols.splitlines() if s.startswith(prefix)}
    expected = names | cleanup
    if calls != expected or imports != expected:
        raise ValueError(f'Unexpected libandroid calls or imports: {sorted((calls ^ expected) | (imports ^ expected))}')
    elf = subprocess.check_output([tools / 'bin/llvm-readelf', '-l', '-d', exe], text=True)
    if '/system/bin/linker]' not in elf or 'Shared library: [libandroid.so]' not in elf:
        raise ValueError('Expected a dynamically linked Android ARMv7 reference')
    return exe


def validate(text, suites):
    groups = ndk_io.groups(suites)
    results = ndk_io.parse(text, suites)
    failed = [(name, label) for name, cases in groups.items()
              for label, value in zip(cases, results[name], strict=True) if value != 1]
    if failed:
        raise ValueError(f'Configuration checks failed: {failed}')
    return sum(map(len, groups.values()))


def toolchain(pin):
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    return sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--moto', action='store_true', help='run only the physical API 28 reference')
    args = parser.parse_args()
    pin = inventory('android-ndk', symbols=True)
    tools = toolchain(pin)
    with tempfile.TemporaryDirectory(prefix='ndk-qualifiers-') as directory:
        root = Path(directory)
        exe = build(tools, root, pin)
        if args.moto:
            outputs, _, device = targets.moto_runs(exe, 0)
            if device['api'] != 28:
                raise ValueError('Expected Android API 28')
            count = validate(outputs[targets.ARM], probe.SUITES)
            print(device['model'], len(probe.groups()), 'exports,', count, 'checks')
            return
        print(targets.ARM, 'API 28 linked only', flush=True)
        for suites in (probe.SUITES, (ndk_qualifier_cases.Configuration(newer=True),)):
            src, image, binary = (root / f'calls{suffix}' for suffix in ('.c', '.zx', ''))
            src.write_text(ndk_io.program(suites))
            behavior.command(behavior.COMPILER, 'source', src, '-o', image)
            behavior.command(behavior.COMPILER, 'build', image, '--target', 'native', '-o', binary)
            for label, command in [('zx', [behavior.RUNNER, image]), ('native', [binary]),
                                   ('portable', ['node', behavior.ROOT / 'tests/coverage/portable.ts', image])]:
                text = subprocess.check_output(command, text=True, timeout=30, cwd=behavior.ROOT)
                print(label, validate(text, suites), 'checks', flush=True)


if __name__ == '__main__':
    main()
