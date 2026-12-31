"""Run a saved AArch64 FPSR program through each native exporter."""
from pathlib import Path
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

# Capture status after each operation, before the next can overwrite its result.
# Bit 0 selects an invalid operation vs divide-by-zero. Higher bits vary the
# quotient and trigger either exact, tiny or overflowing multiplication.
BODY = '''
.text
.global main
main:
    stp x20,x30,[sp,#-32]!
    bl getchar
    mov w20,w0
    bl getchar
    and w7,w0,#7
    msr fpsr,xzr
    ucvtf d1,w20
    fmov d2,#3.0
    fdiv d0,d1,d2
    mrs x3,fpsr
    strb w3,[sp,#16]
    fcvtzs w4,d0
    strb w4,[sp,#17]
    and w5,w20,#1
    ucvtf d3,w5
    fmov d4,xzr
    fdiv d0,d3,d4
    mrs x3,fpsr
    strb w3,[sp,#18]
    msr fpsr,xzr
    mrs x3,fpsr
    strb w3,[sp,#19]
    mov x5,#1
    tbz w20,#1,small
    mov x5,#0x7ff0000000000000
    sub x5,x5,#1
small:
    fmov d5,x5
    fmov d6,#0.5
    tbz w20,#2,scale
    fmov d6,#2.0
scale:
    fmul d0,d5,d6
    mrs x3,fpsr
    strb w3,[sp,#20]
    fadd d0,d1,d1
    mrs x3,fpsr
    strb w3,[sp,#21]
    fcvtzu w5,d0
    strh w5,[sp,#22]
    add x6,sp,#16
    ldrb w0,[x6,x7]
    ldp x20,x30,[sp],#32
    ret
'''


def expected(x):
    first = 16 if x % 3 else 0
    sticky = first | (2 if x & 1 else 1)
    # Smallest subnormal times half underflows. Largest finite times two
    # overflows. The other two products are exact.
    product = {0: 24, 2: 0, 4: 0, 6: 20}[x & 6]
    return bytes([first, x//3, sticky, 0, product, product]) + (2*x).to_bytes(2, 'little')


def check(work):
    cases = {bytes([x, i]): b for x in (*range(8), 127, 128, 254, 255)
             for i, b in enumerate(expected(x))}
    source = work / 'status.aarch64.s'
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
    print(f'{len(status)*len(EXPORTS)} linked FPSR executions passed on {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='aarch64-fp-flags-') as folder:
        check(Path(folder))
