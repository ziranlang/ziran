"""Exercise AArch64 widening and sticky saturation through all four ZX exports."""
from pathlib import Path
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

# The first byte supplies the operand. The second selects one byte of the
# completed observation, so no arithmetic or FPSR reads depend on the selector.
BODY = '''
.text
.global main
main:
    stp x20,x30,[sp,#-80]!
    bl getchar
    mov w20,w0
    bl getchar
    cmp w0,#53
    b.hs invalid
    mov w7,w0
    dup v1.16b,w20
    mov w2,#0x80
    ins v1.b[15],w2
    shll v2.8h,v1.8b,#8
    saddw2 v3.8h,v2.8h,v1.16b
    str q3,[sp,#16]

    ins v2.h[5],w20
    eor w3,w20,#0x7f
    lsl w3,w3,#8
    ins v2.h[7],w3
    movi v4.8h,#0
    mov w4,#0x8000
    ins v4.h[7],w4
    movi v0.16b,#255
    mov w5,#0x40000000
    ins v0.s[0],w5
    msr fpsr,xzr
    sqdmlal2 v0.4s,v2.8h,v4.h[7]
    str q0,[sp,#32]
    mrs x5,fpsr
    ubfx w5,w5,#27,#1
    strb w5,[sp,#64]

    // An in-range operation must leave QC set until the explicit clear.
    movi v6.8h,#1
    sqdmull v5.4s,v6.4h,v6.4h
    mrs x5,fpsr
    ubfx w5,w5,#27,#1
    strb w5,[sp,#65]
    msr fpsr,xzr
    mrs x5,fpsr
    ubfx w5,w5,#27,#1
    strb w5,[sp,#66]
    sqrdmulh v2.8h,v2.8h,v4.h[7]
    str q2,[sp,#48]
    mrs x5,fpsr
    ubfx w5,w5,#27,#1
    strb w5,[sp,#67]
    // Scale the original low byte by 1/2, including odd rounding ties.
    mov w4,#0x4000
    ins v4.h[6],w4
    fmov s1,w20
    sqrdmulh h1,h1,v4.h[6]
    umov w1,v1.h[0]
    strb w1,[sp,#68]
    add x6,sp,#16
    ldrb w0,[x6,x7]
    b done
invalid:
    mov w0,#255
done:
    ldp x20,x30,[sp],#80
    ret
'''


def limit(value, bits):
    top = 1 << (bits-1)
    return max(-top, min(top-1, value))


def results(x):
    signed = x if x < 128 else x-256
    raw = [signed*256]*8
    wide = [value + bias for value, bias in zip(raw, [signed]*7 + [-128])]
    raw[5] = x
    raw[7] = ((x ^ 127) - (256 if x >= 128 else 0))*256
    sums = []
    qc = False
    for a, acc in zip(raw[4:], [1 << 30, -1, -1, -1]):
        product = 2*a*(-32768)
        total = acc + limit(product, 32)
        sums.append(limit(total, 32))
        qc |= product != limit(product, 32) or total != sums[-1]
    # Multiplication by the minimum Q15 coefficient is exact negation except
    # for the minimum input, which clamps to +32767 and sets QC again.
    scaled = [limit(-a, 16) for a in raw]
    packed = b''.join((v % (1 << (8*n))).to_bytes(n, 'little')
                      for values, n in [(wide, 2), (sums, 4), (scaled, 2)] for v in values)
    return packed + bytes([qc, qc, 0, -32768 in raw, (x+1)//2])


def check(work):
    cases = {bytes([x, index]): result for x in (0, 127, 128, 192, 193, 255)
             for index, result in enumerate(results(x))}
    cases[bytes([0, 53])] = 255
    src = work / 'widen-fpsr.aarch64.s'
    src.write_text(BODY)
    obj = work / 'reference.o'
    assemble('aarch64', src, obj)
    status = execute('aarch64', obj, cases)
    image = work / 'saved.zx'
    run(ZIRAN, 'build', src, '-o', image)
    src.unlink()
    run(ZIRAN.parent / 'spec/zx-spec/build/zx01-check', image)
    for data, code in status.items():
        run(ZIRAN, 'run', image, data=data, expected=code)
    print(f'{len(status)} Python, Clang/QEMU and source-free ZX comparisons passed', flush=True)
    runtimes = {arch: runtime_objects(arch, work) for arch in TARGETS}
    verify_exports(image, src.name, status, runtimes)
    print(f'{len(status)*len(EXPORTS)} linked export executions passed on {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='aarch64-widen-exports-') as folder:
        check(Path(folder))
