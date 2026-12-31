"""Verify scalar FP16 control, subnormals, NaNs and rounding on linked exports."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

BODY = '''
.arch armv8.2-a+fp16
.text
.global main
main:
    stp x20,x30,[sp,#-32]!
    bl getchar
    mov w20,w0
    bl getchar
    and w7,w0,#15
    and w5,w20,#3
    lsl w5,w5,#22
    tbz w20,#2,configured
    orr w5,w5,#0x80000
    orr w5,w5,#0x2000000
configured:
    msr fpcr,x5
    msr fpsr,xzr
    mov w6,#1
    fmov h1,w6
    fcvt s0,h1
    str s0,[sp,#16]
    fadd h0,h1,h1
    str h0,[sp,#20]
    mov w6,#0x8400
    fmov h1,w6
    fmov h2,#0.5
    fmul h0,h1,h2
    str h0,[sp,#22]
    mrs x6,fpsr
    strb w6,[sp,#30]
    mov w6,#0xfd23
    fmov h1,w6
    fadd h0,h1,h2
    str h0,[sp,#24]
    fmov h1,#-1.0
    fmov h2,#3.0
    fdiv h0,h1,h2
    str h0,[sp,#26]
    mov x6,#0x3ff0000000000000
    movk x6,#0x0200,lsl #32
    fmov d1,x6
    fcvt h0,d1
    str h0,[sp,#28]
    mrs x6,fpsr
    strb w6,[sp,#31]
    add x6,sp,#16
    ldrb w0,[x6,x7]
    ldp x20,x30,[sp],#32
    ret
'''


def expected(mode):
    # FZ16 leaves FCVT unchanged. The arithmetic flushes only in modes 4..7.
    flush, rounding = mode & 4, mode & 3
    flags = 8 if flush else 0
    return pack('<I5HBB', 0x33800000, 0 if flush else 2, 0x8000 if flush else 0x8200,
                0x7e00 if flush else 0xff23, 0xb555 + (rounding == 2),
                0x3c00 + (rounding == 1), flags, flags | 17)


def check(work):
    cases = {bytes([mode, i]): b for mode in range(8) for i, b in enumerate(expected(mode))}
    source = work / 'half.aarch64.s'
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
    print(f'{len(status)*len(EXPORTS)} linked FP16 executions passed on {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='aarch64-half-') as folder:
        check(Path(folder))
