"""Exercise Bionic stack unwinding and static address rendering."""

from hashlib import sha256
import subprocess

import ndk_execinfo_cases
import ndk_io
import ndk_targets as targets

SUITES = (ndk_execinfo_cases,)
INPUTS = (*SUITES, ndk_io)
LIBRARIES = {}
ARCHIVES = {
    targets.X86: {'libdl.a': '894bd9045a2f720216da4d32f01572c7cc19bc8606767123a7c487dfee52b7ad'},
    targets.X64: {'libdl.a': 'd91f1a873cb80c55f1cc328dfd4488848fe0dfeb210c3b1385e3c2e9c7f0eae4'},
    targets.ARM: {'libdl.a': 'f73302e061d779550052948530f4288f1152ea8068474ae00baa87d3edd22864'},
}
UNWIND = {
    targets.X86: ('i386', '257c98a5f45f9ddde20c18218fb39f296f0c8154415ab682e232dbe8015cb804'),
    targets.X64: ('x86_64', 'a1d9a8a7242c22c32c1ce57108f2c4f6687f4af5c0526b207e394f2099e8482a'),
    targets.ARM: ('arm', '988a54bec182e82e27083da3f4d16773c5cf4f393c9be560d9fad1665259a0b4'),
}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


def build(tools, abi, source, names):
    arch, expected = UNWIND[abi]
    unwind = tools / 'lib/clang/19/lib/linux' / arch / 'libunwind.a'
    if sha256(unwind.read_bytes()).hexdigest() != expected:
        raise ValueError(f'{abi} NDK unwind archive mismatch')
    lib = tools / 'sysroot/usr/lib' / abi
    target = 'armv7a-linux-androideabi' if abi == targets.ARM else abi
    compiler = [tools / 'bin/clang', '--target=' + target + '35']
    obj, binary = source.parent / (abi + '.o'), source.parent / abi
    subprocess.run([*compiler, '-std=c99', '-O2', '-fno-builtin', '-funwind-tables',
                    '-c', source, '-o', obj], check=True)
    providers = dict.fromkeys(names, lib / 'libc.a')
    providers.update(dladdr=lib / 'libdl.a', _Unwind_Backtrace=unwind)
    traces = ['-Wl,--trace-symbol=' + name for name in sorted(providers)]
    lines = subprocess.check_output([*compiler, '-static', obj, lib / 'libc.a', lib / 'libdl.a',
                                     unwind, *traces, '-o', binary], text=True).splitlines()
    for name, archive in providers.items():
        if name in names and f'{obj}: reference to {name}' not in lines:
            raise ValueError(f'{abi} missing execinfo call to {name}')
        if not any(line.startswith(f'{archive}(') and line.endswith(f'): definition of {name}') for line in lines):
            raise ValueError(f'{abi} missing {archive.name} definition of {name}')
    headers = subprocess.check_output([tools / 'bin/llvm-readelf', '-l', binary], text=True)
    if 'INTERP' in headers or 'DYNAMIC' in headers:
        raise ValueError(f'{abi} requires dynamic libraries')
    return binary


if __name__ == '__main__':
    import sys
    from ndk_children import observe
    from ndk_libc_reference import verify

    observe(lambda: verify(sys.modules[__name__]))
