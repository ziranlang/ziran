"""Require the public Bionic ARM EABI definitions even when compiler-rt exports the same names."""

import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_aeabi_cases
import ndk_behavior as behavior
import ndk_io
import ndk_targets as targets

SUITES = (ndk_aeabi_cases,)
INPUTS = (*SUITES, ndk_io)
MODULE_INPUTS = ()
LIBRARIES = {}


def groups():
    return ndk_io.groups(SUITES)


def program():
    return ndk_io.program(SUITES)


def parse(text):
    return ndk_io.parse(text, SUITES)


def check_link(lines, obj, archive, names):
    for name in names:
        if f'{obj}: reference to {name}' not in lines:
            raise ValueError(f'No ARM object reference to {name}')
        definitions = [line for line in lines if ': definition of ' in line
                       and line.split()[-1].split('@')[0] == name]
        if definitions != [f'{archive}(__aeabi.o): definition of {name}@@LIBC_N']:
            raise ValueError(f'Expected Bionic definition of {name}, found {definitions}')


def build(tools, abi, source, names):
    if abi != targets.ARM or names != set(groups()):
        raise ValueError('Expected the complete ARMv7 memory ABI')
    behavior.reference_inputs(tools, None, abi)
    archive = tools / 'sysroot/usr/lib' / abi / 'libc.a'
    compiler = [tools / 'bin/clang', '--target=armv7a-linux-androideabi35']
    obj = source.parent / (abi + '.o')
    binary = source.parent / abi
    subprocess.run([*compiler, '-std=c99', '-O2', '-fno-builtin', '-c', source, '-o', obj], check=True)
    # Default Clang link order selects the strong compiler-rt symbols first.
    traces = ['-Wl,--trace-symbol=' + name for name in sorted(names)]
    lines = subprocess.check_output([*compiler, '-static', obj, archive, *traces, '-o', binary], text=True)
    check_link(lines.splitlines(), obj, archive, names)
    headers = subprocess.check_output([tools / 'bin/llvm-readelf', '-l', binary], text=True)
    if 'INTERP' in headers or 'DYNAMIC' in headers:
        raise ValueError('Expected a static ARMv7 executable')
    return binary


if __name__ == '__main__':
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    entries = {f'{targets.ARM}/libc.so:{name}@@LIBC_N' for name in groups()}
    if len(entries) != 12 or entries - set(pin['symbols']):
        raise ValueError('Unexpected ARM EABI inventory')
    with tempfile.TemporaryDirectory(prefix='ndk-aeabi-') as folder:
        source = Path(folder) / 'calls.c'
        source.write_text(program())
        build(tools, targets.ARM, source, set(groups()))
        print(len(entries), 'pinned ARMv7 libc definitions,', sum(map(len, groups().values())), 'checks linked')
