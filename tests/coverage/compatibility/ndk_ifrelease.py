"""Check the ownership of Android interface name and address snapshots."""

from pathlib import Path
import subprocess

import ndk_ifrelease_cases
import ndk_interfaces
import ndk_io
import ndk_targets as targets

SUITES = (ndk_ifrelease_cases,)
INPUTS = (*SUITES, ndk_io, ndk_interfaces)
MODULE_INPUTS = ndk_interfaces.MODULE_INPUTS
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


def build(tools, abi, source, names):
    # Record deallocations inside the static library without replacing its allocator.
    target = 'armv7a-linux-androideabi' if abi == targets.ARM else abi
    compiler = [tools / 'bin/clang', '--target=' + target + '35']
    obj = source.parent / (abi + '.o')
    binary = source.parent / abi
    subprocess.run([*compiler, '-std=c99', '-O2', '-fno-builtin', '-c', source, '-o', obj], check=True)
    symbols = targets.exported_names(abi, names).keys()
    traces = ['-Wl,--trace-symbol=' + name for name in sorted(symbols)]
    lines = subprocess.check_output([*compiler, '-static', obj, '-Wl,--wrap=free',
                                     *traces, '-o', binary], text=True).splitlines()
    archive = tools / 'sysroot/usr/lib' / abi / 'libc.a'
    references = {line.split()[-1] for line in lines if line.startswith(f'{obj}: reference to ')}
    definitions = {line.split()[-1] for line in lines if '): definition of ' in line and
                   Path(line.split('(', 1)[0]).resolve() == archive.resolve()}
    missing = symbols - (references & definitions)
    if missing:
        raise ValueError(f'{abi} missing pinned interface cleanup exports: {sorted(missing)}')
    headers = subprocess.check_output([tools / 'bin/llvm-readelf', '-l', binary], text=True)
    if 'INTERP' in headers or 'DYNAMIC' in headers:
        raise ValueError(f'{abi} requires dynamic libraries')
    return binary
