"""Exercise scaled conversions and widening half-precision FMA on native exports."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

BODY = '''
.arch armv8.2-a+fp16+fp16fml
.text
.global main
main:
    stp x20,x30,[sp,#-48]!
    bl getchar
    and w20,w0,#3
    bl getchar
    and w7,w0,#31
    lsl w5,w20,#22
    msr fpcr,x5
    msr fpsr,xzr
    ldr q0,acc
    ldr q1,left
    ldr q2,right
    fmlal v0.4s,v1.4h,v2.4h
    fmlsl2 v0.4s,v1.4h,v2.h[7]
    str q0,[sp,#16]
    fcvtzs v0.4s,v0.4s,#8
    str d0,[sp,#32]
    mrs x5,fpsr
    strb w5,[sp,#46]
    mov x5,#1
    ucvtf h0,x5,#25
    str h0,[sp,#40]
    mov w5,#-4098
    scvtf h0,w5,#2
    str h0,[sp,#42]
    fmov d0,#-0.5
    fcvtzs x5,d0,#64
    lsr x5,x5,#48
    strh w5,[sp,#44]
    mrs x5,fpsr
    strb w5,[sp,#47]
    add x6,sp,#16
    ldrb w0,[x6,x7]
    ldp x20,x30,[sp],#48
    ret
.section .rodata
.p2align 4
acc: .word 0xbf804000,0x3f800000,0,0
left: .hword 0x3c01,0xc000,0x4200,0x3800,0,0x3800,0x4000,0xbc00
right: .hword 0x3c01,0x4200,0x4000,0x3800,0,0,0,0x4000
'''


def expected(mode):
    # (1+2^-10)^2 - (1+2^-9) leaves exactly 2^-20. Scaling it by
    # 2^8 then truncating raises IXC. A half-ulp subnormal adds UFC.
    return pack('<4fiiHHHBB', 2**-20, -6, 2, 2.25, 0, -1536,
                int(mode == 1), 0xe400 + (mode == 2), 0x8000, 16, 24)


def check(work):
    cases = {bytes([mode, i]): b for mode in range(4) for i, b in enumerate(expected(mode))}
    source = work / 'scaled.aarch64.s'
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
    print(f'{len(status)*len(EXPORTS)} linked scaled executions passed on {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='aarch64-scaled-') as folder:
        check(Path(folder))
