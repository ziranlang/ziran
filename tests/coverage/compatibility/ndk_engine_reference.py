"""Verify OpenSL ES and OpenMAX AL interface IDs against the physical Android libraries."""

import argparse
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import tempfile

from native import inventory
import ndk_behavior as behavior
import ndk_engine as probe
from ndk_engine_cases import IDENTIFIERS
import ndk_targets as targets


LIBRARY = '/system/lib/libOpenSLES.so'
SYSTEM = {
    LIBRARY: '66662a71e031f66a924356287d38bc77cf74c5f27f58e736a2023e09482e6b20',
    '/system/lib/libOpenMAXAL.so': 'fb66424d3bce0b732a6da1c90385e9eac05d7e7fbebb8a95f8d7e0437d65a4ce',
    '/system/lib/libwilhelm.so': '64bf79ce8454d987e2495a8feb7044f2fd6d7c6777223de57b3fa1b427f5f6fb',
}
NDK_FILES = {
    'include/SLES/OpenSLES.h': '580dca493bdf75a0541ed18b7d05b9e087e1bf95fe5e8d52695584670de03e20',
    'include/SLES/OpenSLES_Android.h': '284ad1666c8951068a5d544ab842a4a47410aa2f3a5b9579ca4008e914bf92d7',
    'include/SLES/OpenSLES_AndroidConfiguration.h': '3b3e5e81dc1120448c2f890480c5ccdac68f27b703c20af72e2da311f249c5a9',
    'include/SLES/OpenSLES_AndroidMetadata.h': 'd159a419fcfeaedc471355f4e00269c055d8ba05bc1785db32b77d6bfcd1da4a',
    'include/SLES/OpenSLES_Platform.h': '993bd76a087fd99e12205b9872c19567b0a17098f124ff71800bb1a3e5fef28a',
    'include/OMXAL/OpenMAXAL.h': '9cce239111069946a48d8c6851eb4b289921ed69e6ac9fa1537adc54ff15cf2d',
    'include/OMXAL/OpenMAXAL_Android.h': '9d2fee01fc36793e25fa73462cb66bc3cc32b747ab57b7a400f9530c232c4e12',
    'include/OMXAL/OpenMAXAL_Platform.h': 'c59a27cda619277d744482c9ba01fe62dbfbb6419b09cc358965dd294b7c2b4b',
    'include/jni.h': '5df9074457c041b372f2c68ff646d6e8600cd673a223885e8df21c44c94ec667',
    'lib/arm-linux-androideabi/28/libOpenMAXAL.so': '557d94bc18796ea0efeaa1e8c56c803e26e1c11f053758daaf66fc89b70dcf35',
    'lib/arm-linux-androideabi/28/libOpenSLES.so': '9482a200d215227471b78029e5eb67c1fbb59707335ffe08d0bfb82b61767254',
}
REFERENCE_INPUTS = {**NDK_FILES, **SYSTEM}


def device_program():
    start = 'int main(void) {'
    body = probe.program()
    if body.count(start) != 1:
        raise ValueError('Expected one engine probe entry point')
    checks = ['#include <dlfcn.h>', '''static int in_library(const void *p, const char *file) {
        Dl_info info;
        return dladdr(p, &info) && info.dli_fname && !strcmp(info.dli_fname, file);
    }''', start]
    for symbol, library in sorted(probe.LIBRARIES.items()):
        checks.append(f'    if (!in_library((const void *)&{symbol}, "/system/lib/{library}")) return 81;')
        if symbol in IDENTIFIERS:
            checks.append(f'    if (!in_library({symbol}, "/system/lib/libwilhelm.so")) return 82;')
    return body.replace(start, '\n'.join(checks))


def check_symbols(relocations, imports):
    prefixes = ('SL_IID_', 'XA_IID_', 'slQuery', 'xaQuery', 'slCreate', 'xaCreate')
    branches = ('R_ARM_CALL', 'R_ARM_JUMP24', 'R_ARM_THM_CALL', 'R_ARM_THM_JUMP24')
    refs = [(fields[2], fields[4]) for fields in map(str.split, relocations.splitlines())
            if len(fields) >= 5 and fields[4].startswith(prefixes)]
    calls = {name for kind, name in refs if kind in branches}
    slots = {name for kind, name in refs if kind == 'R_ARM_GOT_PREL' and '_IID_' in name}
    linked = {name.split('@')[0] for name in imports.splitlines() if name.startswith(prefixes)}
    names = set(probe.groups())
    if linked != names or slots != IDENTIFIERS.keys() or calls != names - IDENTIFIERS.keys():
        raise ValueError('Missing or unexpected engine import, data slot or call')


def build(tools, root, pin):
    for path, expected in NDK_FILES.items():
        if sha256((tools / 'sysroot/usr' / path).read_bytes()).hexdigest() != expected:
            raise ValueError(f'Unexpected NDK input: {path}')
    available = {entry.split('@@')[0] for entry in pin['symbols']}
    missing = {f'{targets.ARM}/{lib}:{name}' for name, lib in probe.LIBRARIES.items()} - available
    if missing:
        raise ValueError(f'Missing engine inventory entries: {sorted(missing)}')
    src, obj, exe = (root / f'engine{ext}' for ext in ('.c', '.o', ''))
    src.write_text(device_program())
    clang = [tools / 'bin/clang', '--target=armv7a-linux-androideabi28']
    subprocess.run([*clang, '-std=c99', '-O2', '-fPIC', '-fno-builtin', '-c', src, '-o', obj], check=True)
    subprocess.run([*clang, '-pie', obj, '-lOpenSLES', '-lOpenMAXAL', '-ldl', '-o', exe], check=True)
    readelf = tools / 'bin/llvm-readelf'
    check_symbols(subprocess.check_output([readelf, '-rW', obj], text=True),
                  subprocess.check_output([tools / 'bin/llvm-nm', '-D', '--undefined-only',
                                           '--format=just-symbols', exe], text=True))
    elf = subprocess.check_output([readelf, '-l', '-d', exe], text=True)
    if '/system/bin/linker]' not in elf or any(f'Shared library: [{lib}]' not in elf
                                             for lib in set(probe.LIBRARIES.values())):
        raise ValueError('Both Android engine libraries must be linked dynamically')
    return exe


def validate(text):
    results = probe.parse(text)
    bad = [(name, label) for name, cases in probe.groups().items()
           for label, ok in zip(cases, results[name], strict=True) if not ok]
    if bad:
        raise ValueError(f'Engine checks failed: {bad}')
    return sum(map(len, results.values()))


def check_libraries():
    with (Path.home() / '.cache/harmony/moto.lock').open('a') as lock:
        targets.lock_device(lock)
        text = subprocess.check_output(['adb', '-s', 'ZE2223BQZT', 'shell', 'sha256sum', *SYSTEM],
                                       timeout=15, text=True)
    if [line.split() for line in text.splitlines()] != [[digest, path] for path, digest in SYSTEM.items()]:
        raise ValueError('Android engine or shared implementation changed')


def toolchain(pin):
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    return sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--moto', action='store_true', help='run only on the physical API 28 device')
    args = parser.parse_args()
    pin = inventory('android-ndk', symbols=True)
    with tempfile.TemporaryDirectory(prefix='ndk-engine-') as scratch:
        root = Path(scratch)
        exe = build(toolchain(pin), root, pin)
        if args.moto:
            check_libraries()
            raw, _, device = targets.moto_runs(exe, 0)
            check_libraries()
            if device['api'] != 28:
                raise ValueError('Expected API 28')
            print(device['model'], len(probe.groups()), 'exports,', validate(raw[targets.ARM]), 'checks')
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
