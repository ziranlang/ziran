"""Check high products, UMAAL and halfword packing in all linked ZX exports."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from arm32_vfp import check
from verify import TARGETS, runtime_objects

MAIN = '''
main:
    push {r4,r5,r6,lr}
    sub sp,sp,#40
    bl getchar
    mov r4,r0
    bl getchar
    mov r5,r0
    movw r1,#0xfffe
    movt r1,#0x9234
    add r1,r1,r4
    mov r2,#0x80000000
    movw r3,#0x5678
    movt r3,#0x7fff
    smmul r0,r1,r2
    str r0,[sp]
    smmulr r0,r1,r2
    str r0,[sp,#4]
    smmla r0,r1,r2,r3
    str r0,[sp,#8]
    smmlar r0,r1,r2,r3
    str r0,[sp,#12]
    smmls r0,r1,r2,r3
    str r0,[sp,#16]
    smmlsr r0,r1,r2,r3
    str r0,[sp,#20]
    pkhbt r0,r3,r1,lsl #11
    str r0,[sp,#24]
    pkhtb r0,r3,r1,asr #19
    str r0,[sp,#28]
    umaal r1,r2,r1,r3
    str r1,[sp,#32]
    str r2,[sp,#36]
    ldrb r0,[sp,r5]
    add sp,sp,#40
    pop {r4,r5,r6,pc}
'''


def results(byte):
    x, y, acc = 0x9234fffe + byte, 1 << 31, 0x7fff5678
    signed = x - (1 << 32)
    product = signed * -y
    words = [(value + bias) >> 32
             for value in (product, (acc << 32) + product, (acc << 32) - product)
             for bias in (0, 1 << 31)]
    words += [(acc & 65535) | ((x << 11) & 0xffff0000),
              (acc & 0xffff0000) | ((signed >> 19) & 65535)]
    return pack('<8IQ', *(n & 0xffffffff for n in words), x * acc + x + y)


if __name__ == '__main__':
    with TemporaryDirectory(prefix='arm32-product-exports-') as folder:
        cache = Path(folder)
        runtimes = {arch: runtime_objects(arch, cache) for arch in TARGETS}
        for mode in ('arm', 'thumb'):
            work = cache / mode
            work.mkdir()
            check(work, mode, runtimes, MAIN, results)
