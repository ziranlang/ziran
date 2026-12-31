"""Check overlapping NEON shifts and reductions through saved ZX and native exports."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

MAIN = '''
main:
    push {r4,r5,r6,lr}
    sub sp,sp,#56
    bl getchar
    mov r4,r0
    bl getchar
    mov r5,r0
    ldr r6,=operands
    vld1.8 {d0,d1},[r6]
    vdup.8 d3,r4
    veor d0,d0,d3
    vshll.s8 q0,d0,#3
    vstr d0,[sp]
    vstr d1,[sp,#8]
    vpaddl.s16 q0,q0
    vstr d0,[sp,#16]
    vstr d1,[sp,#24]
    vpadal.u16 q0,q0
    vstr d0,[sp,#32]
    vstr d1,[sp,#40]
    vpmax.s8 d0,d0,d1
    vpmin.u8 d1,d1,d3
    vpadd.i8 d0,d0,d1
    vstr d0,[sp,#48]
    ldrb r0,[sp,r5]
    add sp,sp,#56
    pop {r4,r5,r6,pc}
    .ltorg
    .data
    .balign 8
operands:
    .byte 128,129,0,127,255,1,42,217
    .word 0,0
'''


def results(x):
    def signed(b):
        return b if b < 128 else b - 256

    def pairs(values):
        return zip(values[::2], values[1::2])

    shifted = [signed(v ^ x) * 8 for v in (128, 129, 0, 127, 255, 1, 42, 217)]
    sums = [a + b for a, b in pairs(shifted)]
    accum = pack('<4I', *((v + (v & 65535) + ((v >> 16) & 65535)) & 0xffffffff for v in sums))
    maxima = [max(signed(a), signed(b)) for a, b in pairs(accum)]
    minima = [min(a, b) for a, b in pairs(accum[8:] + bytes([x]) * 8)]
    reduced = bytes((a + b) & 255 for a, b in pairs(maxima + minima))
    return pack('<8h4i', *shifted, *sums) + accum + reduced


def check(work, mode, runtimes):
    header = '.text\n.syntax unified\n.arch armv7-a\n.fpu neon\n.global main\n'
    header += '.thumb\n.thumb_func\n' if mode == 'thumb' else '.arm\n'
    src = work / f'pairs-{mode}.arm.s'
    src.write_text(header + MAIN)
    obj = work / 'reference.o'
    assemble('arm32', src, obj)
    cases = {bytes([x, offset]): code for x in (0, 127, 128, 255)
             for offset, code in enumerate(results(x))}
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
    with TemporaryDirectory(prefix='arm32-pair-exports-') as folder:
        cache = Path(folder)
        runtimes = {arch: runtime_objects(arch, cache) for arch in TARGETS}
        for mode in ('arm', 'thumb'):
            work = cache / mode
            work.mkdir()
            check(work, mode, runtimes)
