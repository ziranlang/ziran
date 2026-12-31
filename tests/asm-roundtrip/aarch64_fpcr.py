"""Exercise all four FPCR FZ/DN combinations through saved ZX and native exports."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

# Select the mode and a byte of the result at runtime. Read back both registers
# before clearing FPCR and check that the sticky flags survive the mode change.
BODY = '''
.text
.global main
main:
    stp x20,x30,[sp,#-48]!
    bl getchar
    and w20,w0,#3
    bl getchar
    and w7,w0,#31
    lsl x5,x20,#24
    msr fpcr,x5
    msr fpsr,xzr
    mov x5,#0x8010000000000000
    fmov d1,x5
    fmov d2,#0.5
    fmul d0,d1,d2
    str d0,[sp,#16]
    mrs x3,fpsr
    strb w3,[sp,#40]
    mov x5,#1
    fmov d1,x5
    fadd d0,d1,d1
    str d0,[sp,#24]
    mrs x3,fpsr
    strb w3,[sp,#41]
    mov x5,#0xfff0000000000000
    add x5,x5,#123
    fmov d1,x5
    fadd d0,d1,d2
    str d0,[sp,#32]
    mrs x3,fpsr
    strb w3,[sp,#42]
    mrs x3,fpcr
    str w3,[sp,#44]
    msr fpcr,xzr
    mrs x3,fpsr
    strb w3,[sp,#43]
    add x6,sp,#16
    ldrb w0,[x6,x7]
    ldp x20,x30,[sp],#48
    ret
'''


def expected(mode):
    flush = mode & 1
    product = 0x8000000000000000 if flush else 0x8008000000000000
    nan = 0x7ff8000000000000 if mode & 2 else 0xfff800000000007b
    sticky = 0x88 if flush else 0
    return pack('<QQQBBBBI', product, 0 if flush else 2, nan, 8 if flush else 0,
                sticky, sticky | 1, sticky | 1, mode << 24)


def check(work):
    cases = {bytes([mode, i]): b for mode in range(4) for i, b in enumerate(expected(mode))}
    source = work / 'fpcr.aarch64.s'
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
    print(f'{len(status)*len(EXPORTS)} linked FPCR executions passed on {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='aarch64-fpcr-') as folder:
        check(Path(folder))
