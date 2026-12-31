"""Compare runtime-selected AArch64 rounding through all four linked exports."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

BODY = '''
.text
.global main
main:
    stp x20,x30,[sp,#-48]!
    bl getchar
    and w20,w0,#3
    bl getchar
    and w7,w0,#31
    lsl x5,x20,#22
    msr fpcr,x5
    msr fpsr,xzr
    fmov d1,#1.0
    fmov d2,#10.0
    fdiv d0,d1,d2
    str d0,[sp,#16]
    fneg d1,d1
    fdiv d0,d1,d2
    str d0,[sp,#24]
    mov x5,#0x1000000
    add x5,x5,#1
    scvtf s0,x5
    str s0,[sp,#32]
    mov x5,#0x3ff0000000000000
    movk x5,#0x1000,lsl #16
    fmov d1,x5
    fcvt s0,d1
    str s0,[sp,#36]
    fmov d1,#-1.5
    frintx d0,d1
    fcvtzs w5,d0
    strb w5,[sp,#40]
    mrs x5,fpsr
    strb w5,[sp,#41]
    fsub d0,d1,d1
    fmov x5,d0
    lsr x5,x5,#63
    strb w5,[sp,#42]
    mov w5,#0x7f000000
    fmov s1,w5
    fmov s2,#2.0
    fmul s0,s1,s2
    str s0,[sp,#44]
    mrs x5,fpsr
    strb w5,[sp,#43]
    add x6,sp,#16
    ldrb w0,[x6,x7]
    ldp x20,x30,[sp],#48
    ret
'''


def expected(mode):
    # Nearest rounds the magnitude of 1/10 up. The two halfway conversions
    # round down to even. The final multiplication is exactly 2**128.
    tenth = 0x3fb9999999999999
    up, down = mode == 1, mode == 2
    return pack('<QQIIBBBBI', tenth + (mode == 0 or up),
                (1 << 63) + tenth + (mode == 0 or down),
                0x4b800000 + up, 0x3f800000 + up, 254 if mode in (0, 2) else 255,
                16, down, 20, 0x7f800000 if mode in (0, 1) else 0x7f7fffff)


def check(work):
    cases = {bytes([mode, i]): b for mode in range(4) for i, b in enumerate(expected(mode))}
    source = work / 'rounding.aarch64.s'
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
    print(f'{len(status)*len(EXPORTS)} linked rounding executions passed on {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='aarch64-rounding-') as folder:
        check(Path(folder))
