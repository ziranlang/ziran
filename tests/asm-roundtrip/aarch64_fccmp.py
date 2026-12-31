"""Verify predicated FP comparisons and suppressed exceptions on linked exports."""
from pathlib import Path
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

# One input supplies NZCV and two operand selectors. Record IOC before and
# after FCCMPE, which must read the flags produced by FCCMP.
BODY = '''
.text
.global main
main:
    stp x29,x30,[sp,#-16]!
    bl getchar
    mov w1,#0x7f800000
    add w1,w1,#1
    tbnz w0,#4,signal
    orr w1,w1,#0x400000
signal:
    fmov s1,w1
    fmov s2,#1.0
    mov x2,#0x7ff8000000000000
    fmov d3,x2
    tbnz w0,#5,compare
    fmov d3,#-1.0
compare:
    fmov d4,#1.0
    msr fpsr,xzr
    lsl w3,w0,#28
    msr nzcv,x3
    fccmp s1,s2,#4,ge
    mrs x4,fpsr
    cset w5,vs
    fccmpe d3,d4,#6,eq
    mrs x6,fpsr
    mrs x7,nzcv
    lsr x0,x7,#28
    orr w0,w0,w4,lsl #4
    orr w0,w0,w5,lsl #5
    orr w0,w0,w6,lsl #6
    ldp x29,x30,[sp],#16
    ret
'''


def expected(value):
    first = bool(value & 8) == bool(value & 1)
    invalid = first and bool(value & 16)
    second_nan = not first and bool(value & 32)
    nzcv = 6 if first else 3 if second_nan else 8
    return nzcv | (invalid << 4) | (first << 5) | ((invalid or second_nan) << 6)


def check(work):
    cases = {bytes([value]): expected(value) for value in range(64)}
    source = work / 'compare.aarch64.s'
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
    print(f'{len(status)*len(EXPORTS)} linked FCCMP executions passed on {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='aarch64-fccmp-') as folder:
        check(Path(folder))
