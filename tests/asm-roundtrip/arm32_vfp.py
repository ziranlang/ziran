"""Check complete scalar results and cumulative FPSCR after source deletion."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

MAIN = '''
main:
    push {r4,r5,r6,lr}
    sub sp,sp,#72
    bl getchar
    lsl r4,r0,#22
    bl getchar
    mov r5,r0
    vmsr fpscr,r4
    vmov.f64 d0,#1.0
    mov r1,#1
    mov r2,#0
    vmov d1,r1,r2
    vmov.f64 d2,#1.0
    vfma.f64 d0,d1,d2
    vstr d0,[sp]
    vmrs r0,fpscr
    str r0,[sp,#8]
    vmov.f32 s0,#1.0
    vmov s1,r1
    vmls.f32 s0,s1,s0
    vstr s0,[sp,#12]
    vmov.f64 d3,#-1.0
    vadd.f64 d3,d3,d2
    vstr d3,[sp,#16]
    mov r3,#0
    vmov s4,r3
    vdiv.f32 s5,s0,s4
    vsqrt.f32 s6,s5
    vdiv.f32 s7,s4,s4
    vstr s7,[sp,#24]
    vmrs r0,fpscr
    str r0,[sp,#28]
    orr r4,r4,#0x1000000
    vmsr fpscr,r4
    vcmp.f32 s1,#0
    vmrs r0,fpscr
    str r0,[sp,#32]
    bic r4,r4,#0x1000000
    vmsr fpscr,r4
    lsr r1,r4,#8
    add r1,r1,#1
    vmov d16,r1,r4
    vcvt.f64.s16 d16,d16,#8
    vstr d16,[sp,#40]
    vcvt.s32.f64 d16,d16,#9
    vstr d16,[sp,#48]
    vcvt.f64.u32 d16,d16,#32
    vstr d16,[sp,#56]
    mov r1,#0x1000000
    add r1,r1,#1
    vmov s1,r1
    vcvt.f32.u32 s1,s1,#1
    vstr s1,[sp,#36]
    vcvt.u16.f32 s1,s1,#1
    vstr s1,[sp,#64]
    vmrs r0,fpscr
    str r0,[sp,#68]
    ldrb r0,[sp,r5]
    add sp,sp,#72
    pop {r4,r5,r6,pc}
'''


def results(mode):
    control = mode << 22
    scalar = pack('<QIIQIII', 0x3ff0000000000000 + (mode == 1), control | 16,
                  0x3f800000 - (mode in (2, 3)), (mode == 2) << 63, 0x7fc00000,
                  control | 19, control | 0x61000080)
    # Conversion from the low signed halfword ignores the rest of D16.
    # The halfway fixed-to-single case always rounds to even, then saturates.
    x = ((mode << 14) + 1 + 32768) % 65536 - 32768
    return scalar + pack('<fdqdII', 2**23, x / 256, x * 2,
                         (x * 2 & 0xffffffff) / 2**32, 65535, control | 17)


def check(work, mode, runtimes, main=MAIN, expected=results):
    header = '.text\n.syntax unified\n.arch armv7-a\n.fpu neon-vfpv4\n.global main\n'
    header += '.thumb\n.thumb_func\n' if mode == 'thumb' else '.arm\n'
    src = work / f'vfp-{mode}.arm.s'
    src.write_text(header + main)
    obj = work / 'reference.o'
    assemble('arm32', src, obj)
    cases = {bytes([m, offset]): code for m in range(4) for offset, code in enumerate(expected(m))}
    status = execute('arm32', obj, cases)
    image = work / 'saved.zx'
    run(ZIRAN, 'build', src, '-o', image)
    src.unlink()
    run(ZIRAN.parent / 'spec/zx-spec/build/zx01-check', image)
    for data, code in status.items():
        run(ZIRAN, 'run', image, data=data, expected=code)
    verify_exports(image, src.name, status, runtimes)
    print(f'{mode}: {len(status)} saved results and {len(status) * len(EXPORTS)} '
          f'exports matched QEMU on {", ".join(EXPORTS)}', flush=True)


if __name__ == '__main__':
    with TemporaryDirectory(prefix='arm32-vfp-exports-') as folder:
        cache = Path(folder)
        runtimes = {arch: runtime_objects(arch, cache) for arch in TARGETS}
        for mode in ('arm', 'thumb'):
            work = cache / mode
            work.mkdir()
            check(work, mode, runtimes)
