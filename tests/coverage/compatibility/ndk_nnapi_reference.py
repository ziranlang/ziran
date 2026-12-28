"""Cross-link Android 9 NNAPI calls without running or counting the reference."""

from hashlib import sha256
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_nnapi as probe
import ndk_sharedmem_reference as sharedmem
import ndk_targets as targets
from ndk_mediaformat_reference import toolchain

LIBRARY = '/system/lib/libneuralnetworks.so'
HEADERS = {
    'include/android/sharedmem.h': sharedmem.HEADER,
    'include/android/NeuralNetworks.h': '400baceb073cc478ed484581dc58c61120e9e362f1185d93e06e5512c529598e',
    'include/android/NeuralNetworksTypes.h': '602b6ea1ce89b5b935f1c7047fda32da645f60dc29aa030ad38b166175740da2',
}
STUBS = {
    targets.ARM: '2f0ed7d05aa55a8fcaf089ec5cc8ec08e313d43c0f233dcf6b7230d02a0209e1',
    targets.ARM64: 'e20e38729ed6444768e8ec651939f9a60024eb054e33c24c213330e924043ee8',
    targets.X86: '2905132d0ce67d22f2f70bd9fd64ac96db482bee9f81de4b404c62401a58c225',
    targets.X64: 'c0b9a4bbe67158328aa5c0496c84ab9ac9d89b723176d92ca00b3fae65daae2e',
}
ANDROID_STUBS = {
    targets.ARM: sharedmem.android.LINK_API_28,
    targets.ARM64: '83cdadcd4eba2908cd894a789af0e983528298079dd1bb0f99c02d8580824816',
    targets.X86: '9e2bdf596ddee83fab2a2fb98a5d26d6b960e3b28209198c048c976427eaf856',
    targets.X64: '081822836de9858ad00131f7ba0896e90007eacc7cef8b3f3374ed6b49848c94',
}
BRANCHES = {
    targets.ARM: {'R_ARM_CALL', 'R_ARM_JUMP24', 'R_ARM_THM_CALL', 'R_ARM_THM_JUMP24'},
    targets.ARM64: {'R_AARCH64_CALL26', 'R_AARCH64_JUMP26'},
    targets.X86: {'R_386_PLT32'},
    targets.X64: {'R_X86_64_PLT32'},
}
HELPERS = {f'ANeuralNetworks{kind}_free' for kind in ('Model', 'Compilation', 'Execution', 'Event', 'Memory')}
BINDINGS = {**probe.LIBRARIES, **dict.fromkeys(HELPERS, 'libneuralnetworks.so'),
            'ASharedMemory_create': 'libandroid.so'}
PREFIXES = ('ANeuralNetworks', 'ASharedMemory_')


def device_program(abi=targets.ARM):
    base = '/system/lib64' if abi in (targets.ARM64, targets.X64) else '/system/lib'
    entry = 'int main(void) {'
    checks = ['#include <dlfcn.h>', entry, '  Dl_info info;']
    for name, library in sorted(BINDINGS.items()):
        checks.append(f'  if (!dladdr((const void *)&{name}, &info) || !info.dli_fname || '
                      f'strcmp(info.dli_fname, "{base}/{library}")) return 81;')
    body = probe.program()
    if body.count(entry) != 1:
        raise ValueError('Expected one NNAPI entry point')
    return body.replace(entry, '\n'.join(checks))


def check_symbols(abi, relocations, imports):
    # Taking an address for dladdr is insufficient evidence of a call.
    calls = {fields[4] for fields in map(str.split, relocations.splitlines())
             if len(fields) >= 5 and fields[2] in BRANCHES[abi] and fields[4].startswith(PREFIXES)}
    linked = {name.split('@')[0] for name in imports.splitlines() if name.startswith(PREFIXES)}
    expected = set(BINDINGS)
    if calls != expected or linked != expected:
        raise ValueError(f'{abi} NNAPI calls differ by {sorted(calls ^ expected)}, '
                         f'imports by {sorted(linked ^ expected)}')


def build(tools, root, pin, abi=targets.ARM):
    files = {**HEADERS, f'lib/{abi}/28/libneuralnetworks.so': STUBS[abi],
             f'lib/{abi}/28/libandroid.so': ANDROID_STUBS[abi]}
    for path, digest in files.items():
        if sha256((tools / 'sysroot/usr' / path).read_bytes()).hexdigest() != digest:
            raise ValueError(f'Changed NDK input: {path}')
    names = {entry.split('@@')[0] for entry in pin['symbols']}
    missing = {f'{abi}/{lib}:{name}' for name, lib in BINDINGS.items()} - names
    if missing:
        raise ValueError(f'Absent from pinned inventory: {sorted(missing)}')
    target = 'armv7a-linux-androideabi' if abi == targets.ARM else abi
    clang = [tools / 'bin/clang', f'--target={target}28']
    source, obj, exe = (root / f'nnapi-{abi}{ext}' for ext in ('.c', '.o', ''))
    source.write_text(device_program(abi))
    subprocess.run([*clang, '-O2', '-std=c99', '-Wall', '-Werror', '-fPIC', '-fno-builtin',
                    '-c', source, '-o', obj], check=True)
    subprocess.run([*clang, '-pie', obj, '-lneuralnetworks', '-landroid', '-ldl', '-o', exe], check=True)
    readelf = tools / 'bin/llvm-readelf'
    check_symbols(abi, subprocess.check_output([readelf, '-rW', obj], text=True),
                  subprocess.check_output([tools / 'bin/llvm-nm', '-D', '--undefined-only',
                                           '--format=just-symbols', exe], text=True))
    elf = subprocess.check_output([readelf, '-l', '-d', exe], text=True)
    linker = 'linker64' if abi in (targets.ARM64, targets.X64) else 'linker'
    if f'/system/bin/{linker}]' not in elf or any(
            f'Shared library: [{lib}]' not in elf for lib in set(BINDINGS.values())):
        raise ValueError(f'Expected an Android NNAPI reference for {abi}')
    return exe


def validate(text):
    outputs = probe.parse(text)
    behavior.check_moto_results(probe, set(probe.groups()), outputs)
    return sum(map(len, outputs.values()))


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-nnapi-') as scratch:
        for abi in STUBS:
            build(toolchain(pin), Path(scratch), pin, abi)
            print(abi, len(probe.groups()), 'NNAPI exports linked only, no coverage recorded')
