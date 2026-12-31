"""Check Clang structure intrinsics, broadcasts, lane transfers and writeback."""
from pathlib import Path
from tempfile import TemporaryDirectory

from verify import CLANG, EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

FUNCTIONS = b'''
#include <arm_neon.h>
uint8x8x3_t decode(unsigned char *src) { return vld3_u8(src); }
void encode(unsigned char *dst, uint8x8x3_t v) { vst3_u8(dst, v); }
'''
MAIN = '''
main:
    push {r4,r5,r6,lr}
    sub sp,sp,#56
    bl getchar
    mov r4,r0
    bl getchar
    mov r5,r0
    ldr r0,=input
    bl decode
    vdup.8 d3,r4
    veor d1,d1,d3
    mov r0,sp
    bl encode
    mov r6,sp
    vld2.16 {d4[],d6[]},[r6:32]!
    mov r1,#9
    vld2.16 {d4[3],d6[3]},[r6],r1
    mov r2,sp
    sub r6,r6,r2
    strb r6,[sp,#48]
    add r6,sp,#24
    vst2.8 {d4,d6},[r6]!
    mov r0,sp
    vld4.8 {d0-d3},[r0]!
    vst4.16 {d0[3],d1[3],d2[3],d3[3]},[r6:64]!
    mov r2,sp
    sub r6,r6,r2
    strb r6,[sp,#49]
    sub r0,r0,r2
    strb r0,[sp,#50]
    ldrb r0,[sp,r5]
    add sp,sp,#56
    pop {r4,r5,r6,pc}
    .ltorg
    .data
    .balign 8
input:
    .byte 0,1,2,3,4,5,6,7,8,9,10,11
    .byte 12,13,14,15,16,17,18,19,20,21,22,23
'''


def results(x):
    # Modify just the middle channel of each triple before interleaving it again.
    data = bytes(i ^ x if i % 3 == 1 else i for i in range(24))
    left = data[:2] * 3 + data[4:6]
    right = data[2:4] * 3 + data[6:8]
    data += bytes(b for pair in zip(left, right) for b in pair)
    # Last halfword from each of the four channels, followed by pointer deltas.
    return data + bytes(b for i in range(4) for b in (data[24+i], data[28+i])) + bytes([13, 48, 32])


def check(work, mode, runtimes):
    listing = run(CLANG, '--target=' + TARGETS['arm32'][0], '-mfpu=neon', '-m' + mode,
                  '-ffreestanding', '-O2', '-S', '-x', 'c', '-', '-o', '-', data=FUNCTIONS).stdout
    for op in (b'vld3.8', b'vst3.8'):
        if op not in listing:
            raise RuntimeError(f'{mode}: missing {op!r}')
    header = '.text\n.syntax unified\n.fpu neon\n.global main\n'
    header += '.thumb\n.thumb_func\n' if mode == 'thumb' else '.arm\n'
    src = work / f'structure-{mode}.arm.s'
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
    with TemporaryDirectory(prefix='arm32-structure-exports-') as folder:
        cache = Path(folder)
        runtimes = {arch: runtime_objects(arch, cache) for arch in TARGETS}
        for mode in ('arm', 'thumb'):
            work = cache / mode
            work.mkdir()
            check(work, mode, runtimes)
