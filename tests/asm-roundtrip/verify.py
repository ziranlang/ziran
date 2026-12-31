#!/usr/bin/env python3
"""Compare real Linux assembly programs, their saved ZX images and native exports."""

import json
import os
import re
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ZIRAN = HERE.parents[1] / 'ziran'
CLANG = os.environ.get('ZIRAN_CLANG', 'clang-19')
# Keep the incoming native stack pointer in a callee-saved register. The
# caller in entry.c checks the separate ZX shadow stack on generated runs.
TARGETS = {
    'arm32': ('armv7-linux-gnueabihf', ['qemu-arm'],
              'mov r8, sp\nbl main\ncmp sp, r8\nbeq 1f\nudf #0\n'
              '1: mov r7, #1\nsvc #0'),
    'aarch64': ('aarch64-linux-gnu', ['qemu-aarch64'],
                'mov x19, sp\nbl main\ncmp sp, x19\nb.eq 1f\nbrk #0\n'
                '1: mov x8, #93\nsvc #0'),
    'x86_64': ('x86_64-linux-gnu', [],
               'mov %rsp, %r12\ncall main\ncmp %r12, %rsp\nje 1f\nud2\n'
               '1: mov %eax, %edi\nmov $60, %eax\nsyscall'),
}
CONTROL = {bytes([x]): status for x, status in (
    (0, 7), (1, 22), (2, 61), (11, 99), (129, 89), (255, 253),
)}
CASES = (
    ('widen.aarch64.s', 'aarch64', 15),
    ('pairs.aarch64.s', 'aarch64', 72),
    ('memory-float.s', 'x86_64', 38),
    ('memory-double.s', 'x86_64', 64),
    *(('control.c', arch, CONTROL) for arch in TARGETS),
    ('nested.asm', 'x86_64', 54),
    ('branch.s', 'x86_64', {b'': 6, b'0': 55, b'A': 91, b'Z': 80}),
    ('lanes.arm.s', 'arm32', 17),
    ('float.aarch64.s', 'aarch64', 31),
    ('packed.s', 'x86_64', 96),
    ('nested.aarch64.s', 'aarch64', 61),
    ("nested.arm.s", "arm32", 54),
    ("lanes.aarch64.s", "aarch64", 14),
    ("float.arm.s", "arm32", 39),
    ("bytes.asm", "x86_64", 55),
    ('sum.arm.s', 'arm32', 45),
    ('sum.aarch64.s', 'aarch64', 66),
    ('sum.s', 'x86_64', 28),
    ('shift.asm', 'x86_64', 75),
)


def run(*args, expected=None, data=b""):
    result = subprocess.run(args, input=data, capture_output=True, timeout=120,
                            env=dict(os.environ, ZIRAN_DISTRIBUTION='direct'))
    unexpected_output = expected is not None and (result.stdout or result.stderr)
    if result.returncode != (expected or 0) or unexpected_output:
        raise RuntimeError(f'{args}: input {data!r}, expected {expected or 0}, got {result.returncode}\n'
                           f'{result.stdout[-800:]!r} {result.stderr[-1500:]!r}')
    return result


def assemble(arch, src, obj):
    if src.suffix == '.asm':
        run('nasm', '-f', 'elf64', src, '-o', obj)
    else:
        run(CLANG, '--target=' + TARGETS[arch][0], '-c', src, '-o', obj)


def typed_entry(arch, obj, index, info):
    symbols = run('nm', '--defined-only', obj).stdout.decode()
    matches = re.findall(rf' T (zx_tu_[0-9a-f]{{64}}_{index})$', symbols, re.M)
    if len(matches) != 1:
        raise RuntimeError(f'{obj}: expected one generated __c_main, found {matches}')
    flags = [f"-DSLOTS={info['modules'][0]['slots']}"]
    for i, fn in enumerate(info['functionTable']):
        if fn['name'] == '__c_getchar_direct':
            flags.append(f'-DINPUT_ID={i}')
    caller = obj.with_suffix('.caller.o')
    run(CLANG, '--target=' + TARGETS[arch][0], '-ffreestanding', '-O2',
        *flags, f'-DBODY="{matches[0]}"', '-c', HERE / 'entry.c', '-o', caller)
    objects = [caller]
    if arch == 'arm32':
        # ARM EABI conversions (including __aeabi_d2ulz) use the base PCS.
        builtins = os.environ.get('ARM_BUILTINS')
        if not builtins:
            ndk = Path.home() / 'Android/Sdk/ndk'
            archives = sorted(ndk.glob('*/toolchains/llvm/prebuilt/linux-x86_64/'
                                       'lib/clang/*/lib/linux/libclang_rt.builtins-arm-android.a'))
            if not archives:
                raise RuntimeError('Set ARM_BUILTINS to the ARM compiler-rt builtins archive')
            builtins = archives[-1]
        objects.append(builtins)
    return objects


def execute(arch, obj, expected, *extra):
    _, emulator, startup = TARGETS[arch]
    entry = obj.with_suffix('.start.s')
    entry.write_text('.text\n.global _start\n_start:\n' + startup + '\n')
    start = entry.with_suffix('.o')
    assemble(arch, entry, start)
    reader = obj.with_suffix('.read.o')
    assemble(arch, HERE / {'arm32': 'read.arm.s', 'aarch64': 'read.aarch64.s',
                           'x86_64': 'read.s'}[arch], reader)
    exe = obj.with_suffix('.elf')
    run('ld.lld-19', '-static', '--gc-sections', '-e', '_start', start, obj, reader, *extra, '-o', exe)
    return {data: run(*emulator, exe, data=data, expected=status).returncode
            for data, status in expected.items()}


def verify(work, name, arch, expected):
    src = work / name
    src.write_bytes((HERE / name).read_bytes())
    if src.suffix == '.c':
        suffix = {'arm32': '.arm.s', 'aarch64': '.aarch64.s', 'x86_64': '.s'}[arch]
        listing = src.with_suffix(suffix)
        run(CLANG, '--target=' + TARGETS[arch][0], '-ffreestanding', '-O2',
            '-fno-unroll-loops', '-S', src, '-o', listing)
        src.unlink()
        src = listing
        name = listing.name
    ref = work / 'reference.o'
    assemble(arch, src, ref)
    if isinstance(expected, int):
        expected = {b'': expected}
    status = execute(arch, ref, expected)
    print(name, 'reference', status, flush=True)
    image = work / 'saved.zx'
    run(ZIRAN, 'build', src, '-o', image)
    src.unlink()
    saved = image.read_bytes()
    for data, code in status.items():
        run(ZIRAN, 'run', image, data=data, expected=code)
    info = json.loads(run(ZIRAN, 'inspect', image, '--details').stdout)
    indices = [i for i, fn in enumerate(info['functionTable'])
               if fn['name'] == '__c_main' and not fn['parameters']]
    if len(info['modules']) != 1 or len(indices) != 1:
        raise RuntimeError(f'{name}: expected one module and one scalar __c_main')
    for target in TARGETS:
        listing = work / (target + '.s')
        run(ZIRAN, 'build', image, '--target', 'asm', '--arch', target, '-o', listing)
        obj = listing.with_suffix('.o')
        assemble(target, listing, obj)
        if image.read_bytes() != saved:
            raise RuntimeError(f'{target} export changed the saved image')
        execute(target, obj, status, *typed_entry(target, obj, indices[0], info))
        print(name, '-> ZX ->', target, status, flush=True)


if __name__ == '__main__':
    failures = []
    for case in CASES:
        try:
            with tempfile.TemporaryDirectory() as folder:
                verify(Path(folder), *case)
        except RuntimeError as error:
            failures.append(f'{case[0]} ({case[1]}): {error}')
    if failures:
        raise SystemExit('\n'.join(failures))
