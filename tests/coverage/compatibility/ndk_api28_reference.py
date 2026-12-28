"""Verify API 28 system calls, library identities and Android linker selection."""

from hashlib import sha256
import subprocess

import ndk_behavior as behavior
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
            'libandroid.so': ''}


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


def build(tools, root, pin, abi, probe, headers, stubs, prefixes, bindings):
    if set(bindings.values()) != set(stubs):
        raise ValueError('Missing or unused Android library pin')
    files = {**headers, **{f'lib/{abi}/28/{lib}': digests[abi] for lib, digests in stubs.items()}}
    for path, digest in files.items():
        if sha256((tools / 'sysroot/usr' / path).read_bytes()).hexdigest() != digest:
            raise ValueError(f'Changed NDK input: {path}')
    names = set(pin['symbols'])
    missing = {f"{abi}/{lib}:{symbol(name, lib, '@@')}" for name, lib in bindings.items()} - names
    if missing:
        raise ValueError(f'Absent from pinned inventory: {sorted(missing)}')
    target = 'armv7a-linux-androideabi' if abi == targets.ARM else abi
    clang = [tools / 'bin/clang', f'--target={target}28']
    stem = probe.__name__.removeprefix('ndk_')
    source, obj, exe = (root / f'{stem}-{abi}{ext}' for ext in ('.c', '.o', ''))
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
