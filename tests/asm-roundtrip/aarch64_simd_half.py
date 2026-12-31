"""Check packed binary16 results and sticky flags after reassembling saved ZX."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

BODY = '''
.arch armv8.2-a+fp16
.text
.global main
main:
    stp x20,x30,[sp,#-48]!
    bl getchar
    mov w20,w0
    bl getchar
    and w7,w0,#31
    and w5,w20,#3
    lsl w5,w5,#22
    tbz w20,#2,configured
    orr w5,w5,#0x80000
    orr w5,w5,#0x2000000
configured:
    msr fpcr,x5
    msr fpsr,xzr
    ldr q1,lanes
    fmov v2.8h,#0.5
    fmul v2.8h,v1.8h,v2.h[7]
    str q2,[sp,#16]
    mrs x5,fpsr
    strb w5,[sp,#44]
    ldr q3,singles
    fcvtn2 v2.8h,v3.4s
    umov x5,v2.d[1]
    str x5,[sp,#32]
    fcvtl2 v2.4s,v2.8h
    str s2,[sp,#40]
    mrs x5,fpsr
    strb w5,[sp,#45]
    fmov v3.4h,#1.0
    fmla v3.4h,v3.4h,v1.h[4]
    faddp h0,v3.2h
    str h0,[sp,#46]
    add x6,sp,#16
    ldrb w0,[x6,x7]
    ldp x20,x30,[sp],#48
    ret
.section .rodata
.p2align 4
lanes: .hword 1,0x8001,0x0400,0x7d23,0x3c00,0xbf00,0x7bff,0x8000
singles: .word 0x33800000,0x3f801000,0xbf801000,0x7f800123
'''


def expected(mode):
    flush, rounding = mode & 4, mode & 3
    up, down = rounding == 1, rounding == 2
    # The first two inputs are subnormals. The third is normal but its
    # product is tiny. FCVT preserves half subnormals even with FZ16 set.
    product = (int(up and not flush), 0x8000 + int(down and not flush),
               0 if flush else 0x200, 0x7e00 if flush else 0x7f23,
               0x3800, 0xbb00, 0x77ff, 0x8000)
    narrow = (1, 0x3c00 + up, 0xbc00 + down, 0x7e00)
    return pack('<12HIBBH', *product, *narrow, 0x33800000, 9 if flush else 25, 25, 0x4400)


def check(work):
    cases = {bytes([mode, i]): b for mode in range(8) for i, b in enumerate(expected(mode))}
    source = work / 'simd-half.aarch64.s'
    source.write_text(BODY)
    obj = work / 'reference.o'
    assemble('aarch64', source, obj)
    status = execute('aarch64', obj, cases)
    image = work / 'saved.zx'
    run(ZIRAN, 'build', source, '-o', image)
    source.unlink()
    run(ZIRAN.parent / 'spec/zx-spec/build/zx01-check', image)
    for data, value in status.items():
        run(ZIRAN, 'run', image, data=data, expected=value)
    print(f'{len(status)} Python / Clang / QEMU / source-free ZX comparisons passed', flush=True)
    runtimes = {arch: runtime_objects(arch, work) for arch in TARGETS}
    verify_exports(image, source.name, status, runtimes)
    print(f'{len(status)*len(EXPORTS)} linked SIMD FP16 executions passed on {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='aarch64-simd-half-') as folder:
        check(Path(folder))
