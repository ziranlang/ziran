"""Run source-free ARMv7 and Thumb-2 DSP images through all native exporters."""
from pathlib import Path
from tempfile import TemporaryDirectory

from verify import EXPORTS, TARGETS, ZIRAN, assemble, execute, run, runtime_objects, verify_exports

# Read one operand byte and a result-byte index. Save all result words before
# inspecting a byte so every input runs the entire chain of flag consumers.
BODY = '''
.global main
main:
    push {r4-r10,lr}
    bl getchar
    mov r10,r0
    bl getchar
    mov r3,r0
    movw r1,#0x0101
    movt r1,#0x0101
    mul r1,r10,r1
    movw r2,#0xfe01
    movt r2,#0x817f
    mov r0,#0
    msr APSR_nzcvqg,r0
    mov r4,r1
    uadd8 r4,r4,r2
    mov r5,r2
    sel r5,r1,r5
    mov r6,r1
    sasx r6,r6,r2
    movw r7,#0xffff
    movt r7,#0x7fff
    movw r9,#0x7fff
    movt r9,#0x8000
    smladx r7,r4,r9,r7
    mov r8,r2
    mov r9,r1
    smlsldx r8,r9,r8,r4
    uhsub8 r1,r4,r1
    qasx r2,r2,r6
    mrs r0,APSR
    ubfx r10,r0,#16,#4
    ubfx r0,r0,#27,#1
    orr r10,r10,r0,lsl #4
    usada8 r0,r1,r2,r5
    push {r0-r2,r4-r10}
    mov r0,sp
    ldrb r0,[r0,r3]
    add sp,sp,#40
    pop {r4-r10,pc}
'''


def signed(value):
    return ((value & 65535) ^ 32768) - 32768


def results(byte):
    # Model the lanes independently, keeping full precision until packing.
    y = 0x817ffe01
    x = byte * 0x01010101
    sums = [byte + n for n in y.to_bytes(4, 'little')]
    packed = bytes(n % 256 for n in sums)
    selected = bytes(byte if n >= 256 else n - byte for n in sums)
    lo = signed(x) - signed(y >> 16)
    hi = signed(x >> 16) + signed(y)
    exchanged = (lo & 65535) | ((hi & 65535) << 16)
    ge = (3 if lo >= 0 else 0) | (12 if hi >= 0 else 0)
    z = int.from_bytes(packed, 'little')
    product = 0x7fffffff - 32768 * signed(z) + 32767 * signed(z >> 16)
    overflow = not -(1 << 31) <= product < (1 << 31)
    wide = (x << 32) + y + signed(y) * signed(z >> 16) - signed(y >> 16) * signed(z)
    halved = bytes(((n - byte) // 2) & 255 for n in packed)
    sat_lo = max(-32768, min(32767, signed(y) - signed(hi)))
    sat_hi = max(-32768, min(32767, signed(y >> 16) + signed(lo)))
    saturated = sat_lo.to_bytes(2, 'little', signed=True) + sat_hi.to_bytes(2, 'little', signed=True)
    distance = int.from_bytes(selected, 'little') + sum(abs(a - b) for a, b in zip(halved, saturated))
    return ((distance % (1 << 32)).to_bytes(4, 'little') + halved + saturated +
            packed + selected + exchanged.to_bytes(4, 'little') +
            (product % (1 << 32)).to_bytes(4, 'little') +
            (wide % (1 << 64)).to_bytes(8, 'little') + bytes([ge | (overflow << 4)]))


def check(work, mode, cases, runtimes):
    src = work / f'dsp-{mode}.arm.s'
    directive = '.arm' if mode == 'arm' else '.thumb\n.thumb_func'
    src.write_text('.syntax unified\n.arch armv7-a\n.text\n' + directive + '\n' + BODY)
    ref = work / 'reference.o'
    assemble('arm32', src, ref)
    status = execute('arm32', ref, cases)
    image = work / 'saved.zx'
    run(ZIRAN, 'build', src, '-o', image)
    src.unlink()
    run(ZIRAN.parent / 'spec/zx-spec/build/zx01-check', image)
    for data, code in status.items():
        run(ZIRAN, 'run', image, data=data, expected=code)
    verify_exports(image, src.name, status, runtimes)
    print(f'{mode}: {len(status)} QEMU and saved ZX results, '
          f'{len(status) * len(EXPORTS)} native executions on {", ".join(EXPORTS)}', flush=True)


if __name__ == '__main__':
    # 130 makes SMLADX overflow and sets Q while SASX leaves GE at 0b0011.
    cases = {bytes([x, offset]): value for x in (0, 127, 128, 130, 255)
             for offset, value in enumerate(results(x))}
    with TemporaryDirectory(prefix='arm32-dsp-exports-') as folder:
        cache = Path(folder)
        runtimes = {arch: runtime_objects(arch, cache) for arch in TARGETS}
        for mode in ('arm', 'thumb'):
            work = cache / mode
            work.mkdir()
            check(work, mode, cases, runtimes)
