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
TARGETS = {
    'arm32': ('armv7-linux-gnueabihf', ['qemu-arm'], 'bl main\nmov r7, #1\nsvc #0'),
    'aarch64': ('aarch64-linux-gnu', ['qemu-aarch64'], 'bl main\nmov x8, #93\nsvc #0'),
    'x86_64': ('x86_64-linux-gnu', [], 'call main\nmov %eax, %edi\nmov $60, %eax\nsyscall'),
}
CASES = (
    ('sum.arm.s', 'arm32', 45),
    ('sum.aarch64.s', 'aarch64', 66),
    ('sum.s', 'x86_64', 28),
    ('shift.asm', 'x86_64', 75),
)


def run(*args, expected=0):
    result = subprocess.run(args, capture_output=True, timeout=120,
                            env=dict(os.environ, ZIRAN_DISTRIBUTION='direct'))
    if result.returncode != expected or (expected and (result.stdout or result.stderr)):
        raise RuntimeError(f'{args}: expected {expected}, got {result.returncode}\n'
                           f'{result.stdout[-800:]!r} {result.stderr[-1500:]!r}')
    return result


def assemble(arch, src, obj):
    if src.suffix == '.asm':
        run('nasm', '-f', 'elf64', src, '-o', obj)
    else:
        run(CLANG, '--target=' + TARGETS[arch][0], '-c', src, '-o', obj)


def typed_entry(arch, obj, index):
    symbols = run('nm', '--defined-only', obj).stdout.decode()
    matches = re.findall(rf' T (zx_tu_[0-9a-f]{{64}}_{index})$', symbols, re.M)
    if len(matches) != 1:
        raise RuntimeError(f'{obj}: expected one generated __c_main, found {matches}')
    caller = obj.with_suffix('.caller.o')
    run(CLANG, '--target=' + TARGETS[arch][0], '-ffreestanding', '-O2',
        f'-DBODY="{matches[0]}"', '-c', HERE / 'entry.c', '-o', caller)
    return caller


def execute(arch, obj, expected, *extra):
    _, emulator, startup = TARGETS[arch]
    entry = obj.with_suffix('.start.s')
    entry.write_text('.text\n.global _start\n_start:\n' + startup + '\n')
    start = entry.with_suffix('.o')
    assemble(arch, entry, start)
    exe = obj.with_suffix('.elf')
    run('ld.lld-19', '-static', '--gc-sections', '-e', '_start', start, obj, *extra, '-o', exe)
    return run(*emulator, exe, expected=expected).returncode


def verify(work, name, arch, expected):
    src = work / name
    src.write_bytes((HERE / name).read_bytes())
    ref = work / 'reference.o'
    assemble(arch, src, ref)
    status = execute(arch, ref, expected)
    print(name, 'reference', status, flush=True)
    image = work / 'saved.zx'
    run(ZIRAN, 'build', src, '-o', image)
    src.unlink()
    run(ZIRAN, 'run', image, expected=status)
    info = json.loads(run(ZIRAN, 'inspect', image, '--details').stdout)
    indices = [i for i, fn in enumerate(info['functionTable'])
               if fn['name'] == '__c_main' and not fn['parameters']]
    if len(info['modules']) != 1 or len(indices) != 1:
        raise RuntimeError(f'{name}: expected one module and one scalar __c_main')
    saved = image.read_bytes()
    for target in TARGETS:
        listing = work / (target + '.s')
        run(ZIRAN, 'build', image, '--target', 'asm', '--arch', target, '-o', listing)
        obj = listing.with_suffix('.o')
        assemble(target, listing, obj)
        if image.read_bytes() != saved:
            raise RuntimeError(f'{target} export changed the saved image')
        execute(target, obj, status, typed_entry(target, obj, indices[0]))
        print(name, '-> ZX ->', target, status, flush=True)


if __name__ == '__main__':
    failures = []
    for case in CASES:
        try:
            with tempfile.TemporaryDirectory() as folder:
                verify(Path(folder), *case)
        except RuntimeError as error:
            failures.append(f'{case[0]}: {error}')
    if failures:
        raise SystemExit('\n'.join(failures))
