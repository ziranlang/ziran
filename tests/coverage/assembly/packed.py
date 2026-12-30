"""Controlled packed-integer probes with a Python lane model and full register checks."""
from pathlib import Path

from scalar import Vector, ins, mov


def require_host():
    # Never run an optional instruction on a host that cannot execute it.
    required = {'mmx', 'sse2', 'ssse3', 'sse4_1', 'sse4_2', 'fma', 'avx2', 'avx512f', 'avx512bw', 'avx512dq', 'avx512vl'}
    required.update({'bmi1', 'bmi2', 'adx', 'abm', 'popcnt', 'lahf_lm', 'avx512vbmi', 'avx512_vbmi2', 'avx512_bitalg', 'avx512_vpopcntdq', 'avx512cd'})
    flags = [set(line.split(':', 1)[1].split()) for line in Path('/proc/cpuinfo').read_text().splitlines()
             if line.startswith('flags')]
    missing = required - (set.intersection(*flags) if flags else set())
    if missing:
        raise SystemExit('GNU execution requires CPU features: ' + ', '.join(sorted(missing)))


def operations(width, kind):
    """Return the mnemonic and operation on two unsigned lane bit patterns."""
    sign = 1 << (width - 1)
    mask = 2 * sign - 1
    suffix = {8: 'b', 16: 'w', 32: 'd', 64: 'q'}[width]
    mmx, evex = kind == 'mmx', kind == 'evex'

    def signed(x):
        return (x ^ sign) - sign

    def clamp(x):
        return max(-sign, min(sign - 1, x))

    yield 'padd' + suffix, int.__add__
    yield 'psub' + suffix, int.__sub__
    if width < 32:
        yield 'padds' + suffix, lambda x, y: clamp(signed(x) + signed(y))
        yield 'psubs' + suffix, lambda x, y: clamp(signed(x) - signed(y))
        yield 'paddus' + suffix, lambda x, y: min(mask, x + y)
        yield 'psubus' + suffix, lambda x, y: max(0, x - y)
        yield 'pavg' + suffix, lambda x, y: (x + y + 1) // 2
    if width == 16:
        yield 'pmulhw', lambda x, y: signed(x) * signed(y) >> 16
        yield 'pmulhuw', lambda x, y: x * y >> 16
    if width == 16 or (width == 32 and not mmx) or (width == 64 and evex):
        yield 'pmull' + suffix, int.__mul__
    if not evex and (width != 64 or not mmx):
        yield 'pcmpeq' + suffix, lambda x, y: -int(x == y)
        yield 'pcmpgt' + suffix, lambda x, y: -int(signed(x) > signed(y))
    if width < 64 or evex:
        for op, select in [('pmin', min), ('pmax', max)]:
            if not mmx or width == 8:
                yield op + 'u' + suffix, select
            if not mmx or width == 16:
                yield op + 's' + suffix, lambda x, y, fn=select: fn(signed(x), signed(y))
    if (evex and width >= 32) or (not evex and width == 32):
        for op, fn in [('pand', int.__and__), ('por', int.__or__), ('pxor', int.__xor__),
                       ('pandn', lambda x, y: ~x & y)]:
            yield op + (suffix if evex else ''), fn


def pack(values, width):
    mask = (1 << width) - 1
    return sum((value & mask) << (i * width) for i, value in enumerate(values))


def load(reg, size, value, transfer):
    lines = []
    for shift in reversed(range(0, size, 64)):
        lines.extend([ins('movabs', 'q', 'rax', (value >> shift) & ((1 << 64) - 1)), ins('push', 'q', 'rax')])
    return lines + [(f'{transfer} (%rsp), %{reg}', f'{transfer} {reg}, [rsp]'), ins('add', 'q', 'rsp', size // 8)]


def compare(reg, size, expected, transfer):
    # OR all mismatches, so a wrong bit in any lane makes SETE return zero.
    lines = [ins('sub', 'q', 'rsp', size // 8), (f'{transfer} %{reg}, (%rsp)', f'{transfer} [rsp], {reg}'),
             mov('ecx', 0)]
    for shift in range(0, size, 64):
        lines.extend([ins('pop', 'q', 'rax'), ins('movabs', 'q', 'rdx', (expected >> shift) & ((1 << 64) - 1)),
                      ins('xor', 'q', 'rax', 'rdx'), ins('or', 'q', 'rcx', 'rax')])
    lines.append(ins('sete', '', 'al'))
    if size == 64:
        lines.append(('emms', 'emms'))
    return lines


def packed_vectors():
    for kind, size in [('mmx', 64), ('sse', 128), ('vex', 128), ('vex', 256),
                       ('evex', 128), ('evex', 256), ('evex', 512)]:
        reg, transfer = {64: ('mm', 'movq'), 128: ('xmm', 'movdqu'), 256: ('ymm', 'vmovdqu'),
                         512: ('zmm', 'vmovdqu64')}[size]
        left, right = reg + '0', reg + '1'
        for width in (8, 16, 32, 64):
            sign = 1 << (width - 1)
            examples = [(sign - 1, 5), (sign, -7), (-3, -3), (7, -8), (0, 1), (-1, 0), (11, 4), (3, 3)]
            pairs = [examples[i % len(examples)] for i in range(size // width)]
            x, y = (pack(values, width) for values in zip(*pairs))
            setup = load(left, size, x, transfer) + load(right, size, y, transfer)
            for op, fn in operations(width, kind):
                lanes = [fn((x >> shift) & (2 * sign - 1), (y >> shift) & (2 * sign - 1))
                         for shift in range(0, size, width)]
                if kind in ('mmx', 'sse'):
                    target = ins(op, '', left, right)
                else:
                    target = ins('v' + op, '', left, left, right)
                    if kind == 'evex':
                        target = tuple('{evex} ' + text for text in target)
                yield Vector(setup, target, compare(left, size, pack(lanes, width), transfer), 1)


def cleared_slot(size):
    # Every byte of the transfer pattern is nonzero. An omitted or partial
    # store must not see the input bytes left on the stack by load().
    return [ins('push', 'q', 0)] * (size // 64)


def probe_load(reg, size, value, opcode, store):
    clear = (ins('pxor', '', reg, reg) if size <= 128 else
             ins('vpxor' if size == 256 else 'vpxord', '', reg, reg, reg))
    lines = load(reg, size, value, opcode)
    observe = [lines[-1]] + cleared_slot(size) + compare(reg, size, value, store)[1:]
    return Vector([clear] + lines[:-2], lines[-2], observe, 1)


def load_vectors():
    for size, reg, transfers in [
        (64, 'mm0', ['movq']),
        (128, 'xmm0', ['movdqu', 'movups', 'movupd', 'vmovdqu', 'vmovups', 'vmovupd']),
        (256, 'ymm0', ['vmovdqu', 'vmovups', 'vmovupd']),
        (512, 'zmm0', ['vmovups', 'vmovupd']),
    ]:
        value = int.from_bytes(bytes(range(1, size // 8 + 1)), 'little')
        if size >= 128:
            transfers += ['vmovdqu8', 'vmovdqu16', 'vmovdqu32', 'vmovdqu64']
        for transfer in transfers:
            yield probe_load(reg, size, value, transfer, transfer)
