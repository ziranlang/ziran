"""Execute indexed NEON products from Clang after removing the input listing."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import CLANG, EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

FUNCTIONS = b'''
#include <arm_neon.h>
int32x4_t accumulate(int32x4_t a,int16x4_t b,int16x4_t c){return vqdmlal_lane_s16(a,b,c,3);}
int32x4_t rounded(int32x4_t a,int32x2_t b){return vqrdmulhq_lane_s32(a,b,1);}
uint64x2_t subtract(uint64x2_t a,uint32x2_t b,uint32x2_t c){return vmlsl_lane_u32(a,b,c,1);}
'''
# The first input controls all three products. The second selects one result
# byte, including the sticky saturation flag after the non-saturating VMLSL.
MAIN = '''
main:
    push {r4,r5,r6,lr}
    sub sp,sp,#72
    bl getchar
    lsl r4,r0,#8
    bl getchar
    mov r5,r0
    mov r0,#0
    vmsr fpscr,r0
    ldr r6,=operands
    vld1.8 {d0-d3},[r6]
    vdup.16 d2,r4
    bl accumulate
    vst1.8 {d0,d1},[sp]
    lsl r0,r4,#16
    vmov.i32 d2,#1
    vmov.32 d2[1],r0
    bl rounded
    vstr d0,[sp,#16]
    vstr d1,[sp,#24]
    vld1.8 {d2,d3},[r6]
    vmov.32 d3[1],r4
    bl subtract
    vstr d0,[sp,#32]
    vstr d1,[sp,#40]
    vld1.8 {d0-d3},[r6]
    lsr r0,r4,#8
    vdup.8 d2,r0
    vmull.p8 q0,d2,d3
    vaddw.u8 q0,q0,d2
    vsubw.u8 q0,q0,d3
    vabal.u8 q0,d2,d3
    vabdl.s8 q2,d2,d3
    vadd.i16 q0,q0,q2
    vstr d0,[sp,#48]
    vstr d1,[sp,#56]
    vmrs r0,fpscr
    ubfx r0,r0,#27,#1
    strb r0,[sp,#64]
    ldrb r0,[sp,r5]
    add sp,sp,#72
    pop {r4,r5,r6,pc}
    .ltorg
    .data
    .balign 8
operands:
    .word 0,-1,0x7fffffff,0x80000000
    .word 0,0,0x76543210,0x80001234
'''


def results(byte):
    x = (byte if byte < 128 else byte - 256) << 8
    accumulators = (0, -1, 0x7fffffff, -0x80000000)
    qc = False

    def saturate(value):
        nonlocal qc
        clipped = min(0x7fffffff, max(-0x80000000, value))
        qc |= clipped != value
        return clipped

    product = saturate(-65536 * x)
    sums = [saturate(a + product) for a in accumulators]
    high = [saturate((a * (x << 16) + (1 << 30)) >> 31) for a in sums]
    words = pack('<4i', *high)
    wide = [(int.from_bytes(words[i:i+8], 'little') - operand * (byte << 8)) % (1 << 64)
            for i, operand in ((0, 0), (8, 0xffffffff))]
    lanes = []
    for y in pack('<II', 0x76543210, 0x80001234):
        polynomial = 0
        for bit in range(8):
            if y & (1 << bit):
                polynomial ^= byte << bit
        distance = abs(byte - y) + abs((byte ^ 128) - (y ^ 128))
        lanes.append((polynomial + byte - y + distance) & 0xffff)
    return pack('<4i4i2Q8HB', *sums, *high, *wide, *lanes, qc)


def check(work, mode, runtimes):
    listing = run(CLANG, '--target=' + TARGETS['arm32'][0], '-mfpu=neon', '-m' + mode,
                  '-ffreestanding', '-O2', '-S', '-x', 'c', '-', '-o', '-', data=FUNCTIONS).stdout
    for op in (b'vqdmlal.s16', b'vqrdmulh.s32', b'vmlsl.u32'):
        if not any(op in line and b'[' in line for line in listing.splitlines()):
            raise RuntimeError(f'{mode}: missing indexed {op!r}')
    header = '.text\n.syntax unified\n.fpu neon\n.global main\n'
    header += '.thumb\n.thumb_func\n' if mode == 'thumb' else '.arm\n'
    src = work / f'neon-{mode}.arm.s'
    src.write_bytes(listing + (header + MAIN).encode())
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
    with TemporaryDirectory(prefix='arm32-neon-exports-') as folder:
        cache = Path(folder)
        runtimes = {arch: runtime_objects(arch, cache) for arch in TARGETS}
        for mode in ('arm', 'thumb'):
            work = cache / mode
            work.mkdir()
            check(work, mode, runtimes)
