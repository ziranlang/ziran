#!/usr/bin/env python3
"""Compare real Linux assembly programs, their saved ZX images and native exports."""

import json
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ZIRAN = HERE.parents[1] / 'ziran'
CLANG = os.environ.get('ZIRAN_CLANG', 'clang-19')
# Keep the incoming native stack pointer in a callee-saved register. The
# caller in initialized.c checks the separate ZX shadow stack on generated runs.
ARM32_START = ('mov r8, sp\nbl main\ncmp sp, r8\nbeq 1f\nudf #0\n'
               '1: mov r7, #1\nsvc #0')
TARGETS = {
    'arm32': ('armv7-linux-gnueabihf', ['qemu-arm'], ARM32_START),
    'armel': ('armv7-linux-gnueabi', ['qemu-arm'], ARM32_START),
    'aarch64': ('aarch64-linux-gnu', ['qemu-aarch64'],
                'mov x19, sp\nbl main\ncmp sp, x19\nb.eq 1f\nbrk #0\n'
                '1: mov x8, #93\nsvc #0'),
    'x86_64': ('x86_64-linux-gnu', [],
               'mov %rsp, %r12\ncall main\ncmp %r12, %rsp\nje 1f\nud2\n'
               '1: mov %eax, %edi\nmov $60, %eax\nsyscall'),
}
# ARM and Thumb-2 interoperate within each ABI, never across float ABIs.
EXPORTS = {'arm32': 'arm32', 'thumb2': 'arm32', 'armel': 'armel',
           'thumb2-soft': 'armel', 'aarch64': 'aarch64', 'x86_64': 'x86_64'}


def arm_mode(target):
    if EXPORTS[target] not in ('arm32', 'armel'):
        return []
    return ['-mthumb' if target in ('thumb2', 'thumb2-soft') else '-marm']


def target_flags(arch):
    flags = ['--target=' + TARGETS[arch][0]]
    if arch == 'armel':
        flags.append('-mfloat-abi=soft')
    return flags


CONTROL = {bytes([x]): status for x, status in (
    (0, 7), (1, 22), (2, 61), (11, 99), (129, 89), (255, 253),
)}
# Compare every byte of the returned register pair or x0 through separate
# process exits. Input 128 crosses both the low-word and 64-bit boundaries.
def result_bytes(expression):
    cases = {}
    for operand in (0, 127, 128, 255):
        result = expression(operand) % (1 << 64)
        for offset, byte in enumerate(result.to_bytes(8, 'little')):
            cases[bytes([operand, offset])] = byte
    return cases


def arm_sum(x):
    return (0x89ABCDEFFFFFFF80 + 0x7654321000000000 + x) ^ 0x7152CD936DA4B827


def aarch64_sum(x):
    carry, low = divmod((1 << 64) - 128 + x, 1 << 64)
    mask = bytes([0, 3 + 5, 7 + 11, 13 + 17, 23 + 29 + carry, 0, 0, 0])
    return low ^ int.from_bytes(mask, 'little')


# The two calls contribute the caller mode bit from LR with different
# weights for direct and indirect BLX. Both calls must restore r8-r11.
def saved_arm(x):
    probe = 11 + (3 if x < 127 else 5 if x == 127 else 7)
    return ((x + 19 + 8 * probe - (47 + 32 * probe)) ^ 83) & 255


def saved_thumb(x):
    signed = x if x < 128 else x - 256
    probe = 1 + (13 if signed < -1 else 23 if signed == -1 else 17)
    return ((signed ^ 37) + 71 + 4 * probe - (109 + 32 * probe)) & 255


BRANCH_INPUTS = (0, 1, 126, 127, 128, 129, 254, 255)
INTERWORK_INPUTS = (0, 1, 73, 128, 255)
CASES = (
    ('saved-arm.arm.s', 'arm32', {bytes([x]): saved_arm(x) for x in BRANCH_INPUTS}),
    ('saved-thumb.arm.s', 'arm32', {bytes([x]): saved_thumb(x) for x in BRANCH_INPUTS}),
    ('interwork.arm.s', 'arm32',
     {bytes([x]): (((x + 13) * 5 - 7) ^ 91) & 255 for x in INTERWORK_INPUTS}),
    ('interwork-thumb.arm.s', 'arm32',
     {bytes([x]): ((x ^ 165) * 3 + 20) & 255 for x in INTERWORK_INPUTS}),
    ('carry.arm.s', 'arm32', result_bytes(arm_sum)),
    ('carry.aarch64.s', 'aarch64', result_bytes(aarch64_sum)),
    ('writable.arm.s', 'arm32', {b"\x00": 93, b"\x7f": 156, b"\x80": 29, b"\xff": 92}),
    ('writable.aarch64.s', 'aarch64', {b"\x00": 93, b"\x7f": 156, b"\x80": 29, b"\xff": 92}),
    ('transfer.arm.s', 'arm32', 106),
    ('transfer.aarch64.s', 'aarch64', 114),
    ('rip-index.s', 'x86_64', {b'0': 6, b'1': 11, b'2': 34, b'3': 70}),
    ('rip-float.s', 'x86_64', 38),
    ('rip-double.s', 'x86_64', 64),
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
        run(CLANG, *target_flags(arch), '-c', src, '-o', obj)


def execute(arch, obj, expected):
    _, emulator, startup = TARGETS[arch]
    entry = obj.with_suffix('.start.s')
    entry.write_text('.text\n.global _start\n_start:\n' + startup + '\n')
    start = entry.with_suffix('.o')
    assemble(arch, entry, start)
    reader = obj.with_suffix('.read.o')
    assemble(arch, HERE / {'arm32': 'read.arm.s', 'armel': 'read.arm.s',
                           'aarch64': 'read.aarch64.s', 'x86_64': 'read.s'}[arch], reader)
    exe = obj.with_suffix('.elf')
    run('ld.lld-19', '-static', '--gc-sections', '-e', '_start', start, obj, reader, '-o', exe)
    return {data: run(*emulator, exe, data=data, expected=status).returncode
            for data, status in expected.items()}


def runtime_objects(arch, cache):
    root = ZIRAN.parent
    flags = ['-std=gnu11', '-DZX_PORTABLE', '-I', root / 'src',
             '-ffunction-sections', '-fdata-sections']
    if arch != 'x86_64':
        sysroot = Path(os.environ.get('ZIRAN_CROSS_ROOT', Path.home() / '.local/opt/ziran-linux-cross'))
        if not sysroot.is_dir():
            sysroot = Path('/')
        prefix = sysroot / 'usr'
        triple = TARGETS[arch][0].replace('armv7-', 'arm-')
        flags += [*target_flags(arch), f'--sysroot={sysroot}',
                  '-isystem', prefix / triple / 'include',
                  f'--gcc-install-dir={prefix}/lib/gcc-cross/{triple}/14']
    sources = run('make', '-s', '-f', root / 'zx-runtime/portable.mk',
                  '--eval=print:;@echo $(ZX_PORTABLE)', 'print').stdout.decode().split()
    sources.extend(['src/zx/context.c', 'src/zx/compiled.c'])
    objects = []
    for source in sources:
        part = cache / (arch + '-' + Path(source).stem + '.o')
        run(CLANG, *flags, '-c', root / source, '-o', part)
        objects.append(part)
    return flags, objects


def execute_export(arch, obj, index, expected, runtime):
    flags, objects = runtime
    exe = obj.with_suffix('.elf')
    run(CLANG, *flags, '-fuse-ld=lld-19', '-static', '-Wl,--gc-sections',
        f'-DMAIN_INDEX={index}', HERE / 'initialized.c', obj, *objects,
        '-lm', '-pthread', '-o', exe)
    for data, code in expected.items():
        run(*TARGETS[arch][1], exe, data=data, expected=code)


def verify(work, name, arch, expected, runtimes):
    src = work / name
    src.write_bytes((HERE / name).read_bytes())
    if src.suffix == '.c':
        suffix = {'arm32': '.arm.s', 'armel': '.arm.s',
                  'aarch64': '.aarch64.s', 'x86_64': '.s'}[arch]
        listing = src.with_suffix(suffix)
        run(CLANG, *target_flags(arch), '-ffreestanding', '-O2',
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
    for data, code in status.items():
        run(ZIRAN, 'run', image, data=data, expected=code)
    verify_exports(image, name, status, runtimes, verbose=True)


def verify_exports(image, name, status, runtimes, *, verbose=False):
    """Execute each native export of the same source-free image."""
    work = image.parent
    saved = image.read_bytes()
    info = json.loads(run(ZIRAN, 'inspect', image, '--details').stdout)
    indices = [i for i, fn in enumerate(info['functionTable'])
               if fn['name'] == '__c_main' and not fn['parameters']]
    if len(info['modules']) != 1 or len(indices) != 1:
        raise RuntimeError(f'{name}: expected one module and one scalar __c_main')
    for target, arch in EXPORTS.items():
        listing = work / (target + '.s')
        run(ZIRAN, 'build', image, '--target', 'asm', '--arch', target, '-o', listing)
        obj = listing.with_suffix('.o')
        assemble(arch, listing, obj)
        mode = arm_mode(target)
        if mode:
            if (b'.thumb_func' in listing.read_bytes()) != (mode == ['-mthumb']):
                raise RuntimeError(f'{name}: wrong instruction set for {target}')
            attrs = run('env', 'LC_ALL=C', 'readelf', '-A', obj).stdout
            if (b'Tag_ABI_VFP_args: VFP registers' in attrs) != (arch == 'arm32'):
                raise RuntimeError(f'{name}: wrong float ABI for {target}')
        if image.read_bytes() != saved:
            raise RuntimeError(f'{target} export changed the saved image')
        execute_export(arch, obj, indices[0], status, runtimes[arch])
        if verbose:
            print(name, '-> ZX ->', target, status, flush=True)


def main(cache):
    runtimes = {arch: runtime_objects(arch, cache) for arch in TARGETS}
    failures = []
    for case in CASES:
        try:
            with tempfile.TemporaryDirectory() as folder:
                verify(Path(folder), *case, runtimes)
        except RuntimeError as error:
            failures.append(f'{case[0]} ({case[1]}): {error}')
    if failures:
        raise SystemExit('\n'.join(failures))


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        main(Path(folder))
