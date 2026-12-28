"""Android libz checks against pinned static NDK archives."""

import ndk_io
import ndk_targets as targets
import ndk_zlib_cases

SUITES = (ndk_zlib_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ('modules/zip/codecs.c', 'modules/zip/codecs.h', 'modules/zip/deflate.c',
                 'modules/zip/deflate.h', 'modules/zip/archive.h')
ARCHIVES = {
    targets.X86: {'libz.a': '07570e89074c23ce19dacf657cec272021e8bad9790a33b1f01cb92bdbcc176c'},
    targets.X64: {'libz.a': '4d875d20e9865aa07cc99af8f9d3672a2c214579aa4fa329fc7fd8ea6dad1419'},
    targets.ARM64: {'libz.a': '7fd7a5e2d575f93d1121fb2862bdc6930dec11b4e460b35f9dd7fd5d14a21898'},
    targets.ARM: {'libz.a': '88b640b47feac0319571f411160ef0976142d87a056f6b668cb524b9de8e241c'},
}


def groups():
    return ndk_io.groups(SUITES)


LIBRARIES = dict.fromkeys(groups(), 'libz.so')


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


def build(tools, abi, source, names):
    """Check the object calls and require each definition from the pinned libz.a."""
    from hashlib import sha256
    import subprocess

    archive = tools / 'sysroot/usr/lib' / abi / 'libz.a'
    if sha256(archive.read_bytes()).hexdigest() != ARCHIVES[abi]['libz.a']:
        raise ValueError(f'{abi} NDK libz archive mismatch')
    target = 'armv7a-linux-androideabi' if abi == targets.ARM else abi
    compiler = [tools / 'bin/clang', '--target=' + target + '35']
    obj = source.parent / (abi + '.o')
    binary = source.parent / abi
    subprocess.run([*compiler, '-std=c99', '-O2', '-fno-builtin', '-c', source, '-o', obj], check=True)
    traces = ['-Wl,--trace-symbol=' + name for name in sorted(names)]
    lines = subprocess.check_output([*compiler, '-static', obj, archive, '-lm', *traces, '-o', binary],
                                    text=True).splitlines()
    references = {line.split()[-1] for line in lines if line.startswith(f'{obj}: reference to ')}
    definitions = {line.split()[-1] for line in lines if line.startswith(f'{archive}(') and
                   '): definition of ' in line}
    missing = set(names) - (references & definitions)
    if missing:
        raise ValueError(f'{abi} missing pinned libz calls: {sorted(missing)}')
    headers = subprocess.check_output([tools / 'bin/llvm-readelf', '-l', binary], text=True)
    if 'INTERP' in headers or 'DYNAMIC' in headers:
        raise ValueError(f'{abi} requires dynamic libraries')
    return binary
