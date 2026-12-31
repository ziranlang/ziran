"""Clang atomic loops and local monitor failures through linked native exports."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import CLANG, EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

FUNCTIONS = b'''
unsigned char swap8(unsigned char *p,unsigned char v){return __atomic_exchange_n(p,v,5);}
unsigned short add16(unsigned short *p,unsigned short v){return __atomic_fetch_add(p,v,4);}
int cas(unsigned *p,unsigned v,unsigned w){return __atomic_compare_exchange_n(p,&v,w,0,5,2);}
unsigned long long add64(unsigned long long *p,unsigned long long v){return __atomic_fetch_add(p,v,5);}
'''
MAIN = '''
main:
    push {r4,r5,r6,lr}
    sub sp,sp,#40
    bl getchar
    mov r4,r0
    bl getchar
    mov r5,r0
    ldr r6,=data_words
    mov r0,r6
    mov r1,r4
    bl swap8
    strb r0,[sp,#16]
    add r0,r6,#2
    mov r1,r4
    bl add16
    strh r0,[sp,#18]
    add r0,r6,#4
    mov r1,r4
    mov r2,#99
    bl cas
    strb r0,[sp,#17]
    add r0,r6,#8
    mov r2,r4
    mov r3,#1
    bl add64
    str r0,[sp,#20]
    str r1,[sp,#24]
    ldrex r2,[r6]
    clrex
    strex r0,r4,[r6]
    strb r0,[sp,#28]
    ldrex r2,[r6]
    mov r3,#73
    strb r3,[r6,#1]
    strex r0,r4,[r6]
    strb r0,[sp,#29]
    ldrex r2,[r6]
    cmp r3,#73
    PREDICATE
    strexne r0,r4,[r6]
    strex r0,r2,[r6]
    strb r0,[sp,#30]
    OFFSET
    strb r0,[sp,#31]
    ldm r6,{r0-r3}
    stm sp,{r0-r3}
    ldrb r0,[sp,r5]
    add sp,sp,#40
    pop {r4,r5,r6,pc}
    .ltorg
    .data
    .balign 8
data_words:
    .word 0xfffe0011,127,0xfffffffe,3
'''


def results(x):
    memory = pack('<BBHIQ', x, 73, (65534+x) & 65535, 99 if x == 127 else 127, 0x4fffffffe + x)
    previous = pack('<BBHQ', 17, x == 127, 65534, 0x3fffffffe)
    return memory + previous + bytes([1, 1, 0, 0])


def check(work, mode, runtimes):
    listing = run(CLANG, '--target=' + TARGETS['arm32'][0], '-m' + mode, '-ffreestanding',
                  '-O2', '-S', '-x', 'c', '-', '-o', '-', data=FUNCTIONS).stdout
    for op in ('ldrexb', 'strexb', 'ldrexh', 'strexh', 'ldrex', 'strex', 'ldrexd', 'strexd', 'clrex', 'dmb'):
        assert op.encode() in listing.split(), op
    header = '.text\n.syntax unified\n.global main\n'
    if mode == 'thumb':
        header += '.thumb\n.thumb_func\n'
        offset = 'ldrex r1,[r6,#4]\n    strex r0,r1,[r6,#4]'
    else:
        header += '.arm\n'
        offset = 'add r3,r6,#4\n    ldrex r1,[r3]\n    strex r0,r1,[r3]'
    main = MAIN.replace('PREDICATE', 'it ne' if mode == 'thumb' else '').replace('OFFSET', offset)
    src = work / f'atomic-{mode}.arm.s'
    src.write_bytes(listing + (header + main).encode())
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
    with TemporaryDirectory(prefix='arm32-atomic-exports-') as folder:
        cache = Path(folder)
        runtimes = {arch: runtime_objects(arch, cache) for arch in TARGETS}
        for mode in ('arm', 'thumb'):
            work = cache / mode
            work.mkdir()
            check(work, mode, runtimes)
