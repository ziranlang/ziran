"""Conversions, selection, and independent vector load and store targets."""

from floats import bits
from lanes import MODES, SUFFIX, case, reg, sample, transfer
from packed import cleared_slot, compare, load, pack, probe_load
from scalar import Vector, ins


def conversion_vectors():
    for kind, size in MODES[1:]:
        formats = {'ps': 32, 'pd': 64, 'dq': 32}
        if kind == 'evex':
            formats.update(udq=32, qq=64, uqq=64)
        for src, w in formats.items():
            for dst, out in formats.items():
                if src == dst or (src[0] != 'p' and dst[0] != 'p'):
                    continue
                n = size // max(w, out)
                source, dest = max(128, n * w), max(128, n * out)
                values = [(i + 3) * (-1 if i % 2 and 'u' not in src + dst else 1) for i in range(n)]
                if src[0] == 'p':
                    values = [x + 0.75 for x in values]
                a = [bits(x, w) if src[0] == 'p' else x for x in values]
                for op in ['cvt'] if dst[0] == 'p' else ['cvt', 'cvtt']:
                    result = [
                        bits(x, out) if dst[0] == 'p' else round(x) if op == 'cvt' else int(x) for x in values
                    ]
                    yield case(
                        kind,
                        dest,
                        op + src + '2' + dst,
                        w,
                        a,
                        result + [0] * (dest // out - n),
                        src=source,
                        out=out,
                    )


def select_vectors():
    for size in (128, 256, 512):
        for w, suffix in SUFFIX.items():
            a, b = sample(size, w, 37), sample(size, w, 22)
            n = len(a)
            k = 0x6B292535A0FAA5A6
            take = [bool((k >> i) & 1) for i in range(n)]
            inputs = [ins('movabs', 'q', 'rax', k), ins('kmovq', '', 'k1', 'rax')]
            first, second, dest = (reg(size, i) for i in (1, 2, 0))
            setup = (
                inputs
                + load(first, size, pack(a, w), transfer(size))
                + load(second, size, pack(b, w), transfer(size))
            )
            for tag in ['p'] + ([''] if w >= 32 else []):
                ending = suffix if tag else 'ps' if w == 32 else 'pd'
                for op in ('compress', 'expand', 'blendm'):
                    name = 'v' + tag + op + ending
                    it = iter(a)
                    if op == 'compress':
                        result = [x for x, yes in zip(a, take) if yes] + [0] * take.count(False)
                    elif op == 'expand':
                        result = [next(it) if yes else 0 for yes in take]
                    else:
                        result = [y if yes else x for x, y, yes in zip(a, b, take)]
                    att, intel = ins(name, '', dest, first, *([second] if op == 'blendm' else []))
                    zero = '' if op == 'blendm' else '{z}'
                    target = (att + '{%k1}' + zero, intel.replace(dest, dest + '{k1}' + zero))
                    yield Vector(setup, target, compare(dest, size, pack(result, w), transfer(size)), 1)
            if w >= 32:
                offset = 1
                yield case('evex', size, 'align' + suffix, w, a, b[offset:] + a[:offset], b, offset)
                d = sample(size, w, 0xA5)
                yield case(
                    'evex',
                    size,
                    'pternlog' + suffix,
                    w,
                    a,
                    [x ^ y ^ z for x, y, z in zip(a, b, d)],
                    b,
                    0x96,
                    third=d,
                )


def move_vectors():
    for kind, size in MODES:
        r = reg(size, 0)
        prefix = 'v' if kind in ('vex', 'evex') else ''
        evex = kind == 'evex'
        value = int.from_bytes(bytes(range(1, size // 8 + 1)), 'little')
        # Align the native stack explicitly and restore the frame pointer before putchar.
        align = [ins('and', 'q', 'rsp', -64)]
        restore = [ins('mov', 'q', 'rsp', 'rbp')]
        names = ['movq'] if size == 64 else ['movaps', 'movapd', 'movups', 'movupd']
        if evex:
            names += ['movdqa32', 'movdqa64', 'movdqu8', 'movdqu16', 'movdqu32', 'movdqu64']
        elif size != 64:
            names += ['movdqa', 'movdqu']
        if size != 64:
            names += ['movntps', 'movntpd', 'movntdq', 'movntdqa']
        for name in names:
            code = ('{evex} ' if evex else '') + prefix + name
            # Unaligned loads already have separate targets except explicit EVEX PS/PD.
            if name in ('movaps', 'movapd', 'movdqa', 'movdqa32', 'movdqa64', 'movntdqa') or (
                evex and size < 512 and name in ('movups', 'movupd')
            ):
                test = probe_load(r, size, value, code, transfer(size))
                yield Vector(align + test.setup, test.target, test.observe + restore, 1)
            if name != 'movntdqa':
                steps = compare(r, size, value, code)
                yield Vector(
                    align + load(r, size, value, transfer(size)) + cleared_slot(size),
                    steps[1],
                    steps[2:] + restore,
                    1,
                )


def transfer_vectors():
    yield from conversion_vectors()
    yield from select_vectors()
    yield from move_vectors()
