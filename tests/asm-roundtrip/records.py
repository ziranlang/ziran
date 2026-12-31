#!/usr/bin/env python3
"""Run from the SDK root with python3 -B tests/asm-roundtrip/records.py."""

import json
from pathlib import Path
import struct
import tempfile

from verify import CLANG, EXPORTS, HERE, TARGETS, ZIRAN, run, runtime_objects, verify_exports


def expected(x):
    # Collapse the transforms algebraically, independent of C record layout.
    aligned = struct.pack('<ffBBHf', 10.875 + x / 2, 0.75 * x - 13, x ^ 165,
                          0x57, (0x8123 * 3 + 112 * x) % 65536, 68 - 2 * x)
    packed = struct.pack('<BfH', (x + 3 + (x ^ 165)) % 256, 17.875 + x * 0.5,
                         (0x8123 * 3 + 125 * x) % 65536)
    return aligned + packed


def prepare_caller(work, target, arch, cases, flags):
    mode = {'arm32': ['-marm'], 'thumb2': ['-mthumb', '-march=armv7-a']}.get(target, [])
    caller = work / (target + '.caller.o')
    run(CLANG, *flags, *mode, '-O2', '-Dmain=caller', '-c', HERE / 'records.caller.c',
        '-o', caller)
    # Use the same caller object on both links. The native reference callee
    # and its startup shim are gone before the SDK builds the image.
    ref = work / 'reference'
    start = work / 'start.c'
    start.write_text('int caller(void); int main(void) { return caller(); }\n')
    run(CLANG, *flags, *mode, '-O2', '-static', '-fuse-ld=lld-19', start, caller,
        HERE / 'records.c', '-o', ref)
    for data, code in cases.items():
        run(*TARGETS[arch][1], ref, data=data, expected=code)
    ref.unlink()
    start.unlink()
    return mode, caller


def check_caller(work, target, arch, functions, cases, runtime, mode, caller):
    flags, objects = runtime
    bridge = work / (target + '.bridge.o')
    run(CLANG, *flags, *mode, '-O2', '-DTRANSFORM=' + str(functions['transform']),
        '-DADJUST=' + str(functions['adjust']), '-DMERGE=' + str(functions['merge']),
        '-c', HERE / 'records.bridge.c', '-o', bridge)
    exe = work / (target + '.caller')
    run(CLANG, *flags, '-static', '-fuse-ld=lld-19', '-Wl,--gc-sections', caller, bridge,
        work / (target + '.o'), *objects, '-lm', '-pthread', '-o', exe)
    for data, code in cases.items():
        run(*TARGETS[arch][1], exe, data=data, expected=code)
    print(target, 'separate caller passed', len(cases), flush=True)


def main(work):
    cases = {bytes([x, index]): byte for x in (0, 73, 255)
             for index, byte in enumerate(expected(x))}
    if 199 in cases.values():
        raise RuntimeError('reserved record validation status in oracle')
    runtimes = {arch: runtime_objects(arch, work) for arch in TARGETS}
    callers = {target: prepare_caller(work, target, arch, cases, runtimes[arch][0])
               for target, arch in EXPORTS.items()}
    image = work / 'records.zx'
    with tempfile.TemporaryDirectory(dir=work) as folder:
        src = Path(folder)
        for name in ('records.h', 'records.c', 'records.caller.c'):
            (src / name).write_bytes((HERE / name).read_bytes())
        entry = src / 'main.c'
        entry.write_text('#include "records.c"\n#include "records.caller.c"\n')
        run(ZIRAN, 'build', entry, '-o', image)
    for data, code in cases.items():
        run(ZIRAN, 'run', image, data=data, expected=code)
    info = json.loads(run(ZIRAN, 'inspect', image, '--details').stdout)
    functions = {}
    for i, fn in enumerate(info['functionTable']):
        # The public number entry precedes its internal typed implementation.
        functions.setdefault(fn['name'], i)
    verify_exports(image, 'records', cases, runtimes)
    for target, arch in EXPORTS.items():
        check_caller(work, target, arch, functions, cases, runtimes[arch], *callers[target])


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        main(Path(folder))
