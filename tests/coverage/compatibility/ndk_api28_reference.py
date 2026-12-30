"""Verify API 28 system calls, library identities and Android linker selection."""

import argparse
from hashlib import sha256
from pathlib import Path
import re
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_mediaformat_reference as media
import ndk_targets as targets

BRANCHES = {
    targets.ARM: {'R_ARM_CALL', 'R_ARM_JUMP24', 'R_ARM_THM_CALL', 'R_ARM_THM_JUMP24'},
    targets.ARM64: {'R_AARCH64_CALL26', 'R_AARCH64_JUMP26'},
    targets.X86: {'R_386_PLT32'},
    targets.X64: {'R_X86_64_PLT32'},
}
# libandroid also exports unversioned aliases of the native window calls.
# Require the exact selected library's default export and versioned import.
VERSIONS = {'libnativewindow.so': 'LIBNATIVEWINDOW', 'libneuralnetworks.so': 'LIBNEURALNETWORKS',
            'libandroid.so': '', 'libmediandk.so': ''}


def symbol(name, library, separator):
    version = VERSIONS[library]
    return name + separator + version if version else name


def device_program(abi, body, bindings):
    base = '/system/lib64' if abi in (targets.ARM64, targets.X64) else '/system/lib'
    entry = 'int main(void) {'
    checks = ['#include <dlfcn.h>', entry, '  Dl_info info;']
    for name, library in sorted(bindings.items()):
        checks.append(f'  if (!dladdr((const void *)&{name}, &info) || !info.dli_fname || '
                      f'strcmp(info.dli_fname, "{base}/{library}")) return 81;')
    if body.count(entry) != 1:
        raise ValueError('Expected one Android reference entry point')
    return body.replace(entry, '\n'.join(checks))


def check_symbols(abi, relocations, imports, prefixes, bindings):
    # Taking an address for dladdr is insufficient evidence of a call.
    calls = {fields[4] for fields in map(str.split, relocations.splitlines())
             if len(fields) >= 5 and fields[2] in BRANCHES[abi] and fields[4].startswith(prefixes)}
    linked = {name for name in imports.splitlines() if name.startswith(prefixes)}
    expected = set(bindings)
    expected_imports = {symbol(name, lib, '@') for name, lib in bindings.items()}
    if calls != expected or linked != expected_imports:
        raise ValueError(f'{abi} calls differ by {sorted(calls ^ expected)}, '
                         f'imports by {sorted(linked ^ expected_imports)}')


def check_exports(abi, library, bindings, exports):
    required = {symbol(name, lib, '@@') for name, lib in bindings.items() if lib == library}
    missing = required.difference(exports.splitlines())
    if missing:
        raise ValueError(f'Missing API 28 exports from {abi}/{library}: {sorted(missing)}')


def reference_inputs(headers, stubs, libraries):
    if set(libraries) != {'/system/lib/' + name for name in stubs}:
        raise ValueError('Every ARMv7 link stub needs a physical library pin')
    return {**headers, **{f'lib/{targets.ARM}/28/{name}': hashes[targets.ARM]
                         for name, hashes in stubs.items()}, **libraries}


def build(tools, root, pin, abi, probe, headers, stubs, prefixes, bindings):
    if probe.groups().keys() != probe.LIBRARIES.keys() or not probe.LIBRARIES.items() <= bindings.items():
        raise ValueError('Android check groups disagree with the selected export libraries')
    if set(bindings.values()) != set(stubs):
        raise ValueError('Missing or unused Android library pin')
    files = {**headers, **{f'lib/{abi}/28/{lib}': digests[abi] for lib, digests in stubs.items()}}
    for path, digest in files.items():
        if sha256((tools / 'sysroot/usr' / path).read_bytes()).hexdigest() != digest:
            raise ValueError(f'Changed NDK input: {path}')
    for library in stubs:
        path = tools / 'sysroot/usr/lib' / abi / '28' / library
        exports = subprocess.check_output([tools / 'bin/llvm-nm', '-D', '--defined-only', '--extern-only',
                                           '--format=just-symbols', path], text=True)
        check_exports(abi, library, bindings, exports)
    names = set(pin['symbols'])
    missing = {f"{abi}/{lib}:{symbol(name, lib, '@@')}" for name, lib in bindings.items()} - names
    if missing:
        raise ValueError(f'Absent from pinned inventory: {sorted(missing)}')
    target = 'armv7a-linux-androideabi' if abi == targets.ARM else abi
    clang = [tools / 'bin/clang', f'--target={target}28']
    stem = probe.__name__.removeprefix('ndk_')
    # ARMv7 receipts use the program name as the source artifact key.
    if abi != targets.ARM:
        stem += '-' + abi
    source, obj, exe = (root / f'{stem}{ext}' for ext in ('.c', '.o', ''))
    source.write_text(device_program(abi, probe.program(), bindings))
    subprocess.run([*clang, '-O2', '-std=c99', '-Wall', '-Werror', '-fPIC', '-fno-builtin',
                    '-c', source, '-o', obj], check=True)
    libraries = ['-l:' + lib for lib in stubs]
    subprocess.run([*clang, '-pie', obj, *libraries, '-ldl', '-o', exe], check=True)
    readelf = tools / 'bin/llvm-readelf'
    check_symbols(abi, subprocess.check_output([readelf, '-rW', obj], text=True),
                  subprocess.check_output([tools / 'bin/llvm-nm', '-D', '--undefined-only',
                                           '--format=just-symbols', exe], text=True), prefixes, bindings)
    elf = subprocess.check_output([readelf, '-l', '-d', exe], text=True)
    linker = 'linker64' if abi in (targets.ARM64, targets.X64) else 'linker'
    if f'/system/bin/{linker}]' not in elf or any(
            f'Shared library: [{lib}]' not in elf for lib in set(bindings.values())):
        raise ValueError(f'Expected an Android {stem} reference for {abi}')
    return exe


def validate(probe, text):
    outputs = probe.parse(text)
    behavior.check_moto_results(probe, set(probe.groups()), outputs)
    return sum(map(len, outputs.values()))


def parse_hashes(text, paths, known):
    digests = {}
    for line in text.splitlines():
        fields = line.split()
        if len(fields) != 2 or not re.fullmatch('[0-9a-f]{64}', fields[0]) or fields[1] in digests:
            raise ValueError('Invalid or repeated Android library digest')
        digests[fields[1]] = fields[0]
    if digests.keys() != paths or not known.items() <= digests.items():
        raise ValueError('Unexpected Android system libraries or changed dependency')
    return digests


def system_hashes(bindings, known):
    paths = {'/system/lib/' + lib for lib in bindings.values()}
    with (Path.home() / '.cache/harmony/moto.lock').open('a') as lock:
        targets.lock_device(lock)
        text = subprocess.check_output(['adb', '-s', 'ZE2223BQZT', 'shell', 'sha256sum', *sorted(paths)],
                                       timeout=15, text=True)
    return parse_hashes(text, paths, known)


def main(probe, build, bindings, known):
    parser = argparse.ArgumentParser(description=probe.__doc__)
    parser.add_argument('--moto', action='store_true', help='run once on the physical API 28 Moto without timing')
    args = parser.parse_args()
    pin = inventory('android-ndk', symbols=True)
    tools = media.toolchain(pin)
    with tempfile.TemporaryDirectory(prefix='ndk-api28-') as scratch:
        root = Path(scratch)
        if not args.moto:
            for abi in BRANCHES:
                build(tools, root, pin, abi)
                print(abi, len(probe.groups()), 'exports linked only, no coverage recorded')
            return
        exe = build(tools, root, pin)
        before = system_hashes(bindings, known)
        outputs, _, device = targets.moto_runs(exe, 0)
        if device['api'] != 28 or before != system_hashes(bindings, known):
            raise ValueError('Expected API 28 with unchanged system libraries')
        count = validate(probe, outputs[targets.ARM])
        print(device['model'], count, 'checks passed, no coverage or timings recorded')
        for path, digest in sorted(before.items()):
            print(digest, path)
