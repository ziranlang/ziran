"""Exercise scalar and packed half results and FPSCR in every linked export."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from arm32_vfp import check
from verify import TARGETS, runtime_objects

MAIN = '''
main:
    push {r4,r5,r6,lr}
    sub sp,sp,#56
    bl getchar
    lsl r4,r0,#22
    bl getchar
    mov r5,r0
    vmsr fpscr,r4
    ldr r6,=inputs
    vld1.32 {d2,d3},[r6]!
    vneg.f32 s1,s4
    vcvtb.f16.f32 s0,s4
    vcvtt.f16.f32 s0,s1
    vstr s0,[sp]
    vcvtb.f32.f16 s2,s0
    vcvtt.f32.f16 s3,s0
    vstr d1,[sp,#4]
    vmrs r0,fpscr
    str r0,[sp,#12]
    vcvt.f16.f32 d2,q1
    vstr d2,[sp,#16]
    vcvt.f32.f16 q1,d2
    vstr d2,[sp,#24]
    vstr d3,[sp,#32]
    vmrs r0,fpscr
    str r0,[sp,#40]
    orr r4,r4,#0x4000000
    vmsr fpscr,r4
    vld1.32 {d0},[r6]
    vcvtb.f16.f32 s0,s0
    vcvtt.f16.f32 s0,s1
    vstr s0,[sp,#44]
    vcvtb.f32.f16 s0,s0
    vstr s0,[sp,#48]
    vmrs r0,fpscr
    str r0,[sp,#52]
    ldrb r0,[sp,r5]
    add sp,sp,#56
    pop {r4,r5,r6,pc}
    .ltorg
    .data
    .balign 8
inputs:
    .word 0x3f801000,0x80000000,0x7f800001,0x33800000
    .word 0x47800000,0xff800000
'''


def results(mode):
    # The two midpoint inputs round away from zero only in their respective
    # directed modes. SIMD uses nearest-even and quiets the signaling NaN.
    control = mode << 22
    low, high = 0x3c00 + (mode == 1), 0xbc00 + (mode == 2)
    scalar = pack('<HHffI', low, high, 1 + (mode == 1) / 1024,
                  -1 - (mode == 2) / 1024, control | 16)
    vector = pack('<4H5I', 0x3c00, 0x8000, 0x7e00, 1, 0x3f800000,
                  0x80000000, 0x7fc00000, 0x33800000, control | 17)
    # Alternative half has a finite exponent 31 and saturates infinity with IOC.
    return scalar + vector + pack('<IfI', 0xffff7c00, 65536, control | 0x4000001)


if __name__ == '__main__':
    with TemporaryDirectory(prefix='arm32-half-exports-') as folder:
        cache = Path(folder)
        runtimes = {arch: runtime_objects(arch, cache) for arch in TARGETS}
        for mode in ('arm', 'thumb'):
            work = cache / mode
            work.mkdir()
            check(work, mode, runtimes, MAIN, results)
