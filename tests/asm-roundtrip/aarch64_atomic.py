"""Compare a Clang exclusive loop and reservation failures on linked ZX exports."""
from pathlib import Path
from struct import pack
from tempfile import TemporaryDirectory

from verify import CLANG, EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

ADD = b'''
unsigned bump(unsigned *p, unsigned n) {
    return __atomic_fetch_add(p, n, __ATOMIC_ACQ_REL);
}
'''
BODY = '''
.text
.global main
main:
    stp x20,x21,[sp,#-48]!
    str x30,[sp,#16]
    bl getchar
    mov w20,w0
    bl getchar
    and w21,w0,#15
    add x0,sp,#32
    mov w1,#-128
    stlr w1,[x0]
    mov w1,w20
    bl bump
    str w0,[sp,#36]
    add x6,sp,#32
    ldar w7,[x6]
    str w7,[sp,#40]
    ldaxr w8,[x6]
    add w9,w8,#7
    tbz w20,#0,keep
    clrex
keep:
    dmb ish
    stlxr w10,w9,[x6]
    strb w10,[sp,#44]
    stxr w10,wzr,[x6]
    strb w10,[sp,#45]
    ldxrh w8,[x6]
    eor w9,w8,#255
    tbz w20,#1,unchanged
    stlrb w9,[x6]
unchanged:
    stxrh w10,w20,[x6]
    strb w10,[sp,#46]
    dsb ishst
    isb
    ldarb w10,[x6]
    strb w10,[sp,#47]
    ldrb w0,[x6,x21]
    ldr x30,[sp,#16]
    ldp x20,x21,[sp],#48
    ret
'''


def expected(value):
    original = 0xffffff80
    updated = (original + value) & 0xffffffff
    cleared, changed = value & 1, (value >> 1) & 1
    word = (updated + (0 if cleared else 7)) & 0xffffffff
    word = word ^ 255 if changed else (word & 0xffff0000) | value
    return pack('<IIIBBBB', word, original, updated, cleared, 1, changed, word & 255)


def check(work):
    cases = {bytes([x, i]): b for x in (0, 1, 2, 3, 126, 127, 128, 129, 254, 255)
             for i, b in enumerate(expected(x))}
    generated = run(CLANG, '--target=aarch64-linux-gnu', '-ffreestanding', '-O2',
                    '-mno-outline-atomics', '-S', '-x', 'c', '-', '-o', '-', data=ADD).stdout
    if not all(op in generated for op in (b'ldaxr', b'stlxr', b'cbnz')):
        raise RuntimeError('Clang did not emit an acquire/release exclusive loop')
    source = work / 'atomic.aarch64.s'
    source.write_bytes(BODY.encode() + generated)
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
    print(f'{len(status)*len(EXPORTS)} linked exclusive executions passed on {", ".join(EXPORTS)}')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='aarch64-atomic-') as folder:
        check(Path(folder))
