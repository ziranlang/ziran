"""Register-only SIMD probes with independent Python lane oracles."""

from packed import compare, load, pack
from scalar import Vector, ins

MODES = [('mmx', 64), ('sse', 128), ('vex', 128), ('vex', 256), ('evex', 128), ('evex', 256), ('evex', 512)]
SUFFIX = {8: 'b', 16: 'w', 32: 'd', 64: 'q'}


def reg(size, number):
    return {64: 'mm', 128: 'xmm', 256: 'ymm', 512: 'zmm'}[size] + str(number)


def transfer(size):
    return {64: 'movq', 128: 'movdqu', 256: 'vmovdqu', 512: 'vmovdqu64'}[size]


def instruction(kind, op, *args):
    pair = ins(('v' if kind in ('vex', 'evex') else '') + op, '', *args)
    return tuple('{evex} ' + text for text in pair) if kind == 'evex' else pair


def sample(size, width, seed):
    # Different values across 128-bit boundaries expose incorrect lane selection.
    return [((i * 73 + seed) ^ ((i % 2) << (width - 1))) % (1 << width) for i in range(size // width)]


def case(kind, size, op, width, a, result, other=None, imm=None, *, src=None, out=None, third=None):
    dest = reg(size, 0)
    src = src or size
    first = reg(src, 0 if kind in ('sse', 'mmx') and other is not None else 1)
    setup = load(first, src, pack(a, width), transfer(src))
    args = [dest]
    if first != dest:
        args.append(first)
    if other is not None:
        bits = max(64 if size == 64 else 128, len(other) * width)
        args.append(reg(bits, 2))
        setup += load(args[-1], bits, pack(other, width), transfer(bits))
    if third is not None:
        setup += load(dest, size, pack(third, width), transfer(size))
    if imm is not None:
        args.append(imm)
    assert len(result) * (out or width) == size, (op, size)
    return Vector(
        setup,
        instruction(kind, op, *args),
        compare(dest, size, pack(result, out or width), transfer(size)),
        1,
    )


def lane_vectors():
    for kind, size in MODES:
        evex, mm = kind == 'evex', kind == 'mmx'
        modern = kind in ('evex', 'vex')
        for w, suffix in SUFFIX.items():
            a, b = sample(size, w, 23), sample(size, w, 71)
            n, block = len(a), min(128, size) // w
            sign = 1 << (w - 1)
            signed = [(x ^ sign) - sign for x in a]
            if w < 64 or evex:
                yield case(kind, size, 'pabs' + suffix, w, a, list(map(abs, signed)))
            if not evex and w < 64:
                b[0] = 0
                yield case(
                    kind,
                    size,
                    'psign' + suffix,
                    w,
                    a,
                    [0 if not y else -x if y & sign else x for x, y in zip(a, b)],
                    b,
                )
            if not mm and w >= 32:
                for op, fn in [
                    ('and', int.__and__),
                    ('or', int.__or__),
                    ('xor', int.__xor__),
                    ('andn', lambda x, y: ~x & y),
                ]:
                    yield case(
                        kind,
                        size,
                        op + ('ps' if w == 32 else 'pd'),
                        w,
                        a,
                        [fn(x, y) for x, y in zip(a, b)],
                        b,
                    )
            if not mm or w < 64:
                for high in (False, True):
                    code = 'h' if high else 'l'
                    result = []
                    for base in range(0, n, block):
                        start = base + high * (block // 2)
                        for i in range(start, start + block // 2):
                            result.extend((a[i], b[i]))
                    yield case(
                        kind,
                        size,
                        'punpck' + code + suffix + {8: 'w', 16: 'd', 32: 'q', 64: 'dq'}[w],
                        w,
                        a,
                        result,
                        b,
                    )
                    if w >= 32 and not mm:
                        yield case(kind, size, 'unpck' + code + ('ps' if w == 32 else 'pd'), w, a, result, b)
            if modern:
                yield case(kind, size, 'pbroadcast' + suffix, w, a, [a[0]] * n, src=128)
            if not mm:
                for out in (16, 32, 64):
                    if out <= w:
                        continue
                    for prefix, values in [('pmovzx', a), ('pmovsx', signed)]:
                        yield case(
                            kind,
                            size,
                            prefix + suffix + SUFFIX[out],
                            w,
                            a,
                            values[: size // out],
                            src=max(128, size * w // out),
                            out=out,
                        )
            if w >= 16:
                for op in ('psll', 'psrl', 'psra', 'prol', 'pror'):
                    rotate = op.startswith('pro')
                    if (rotate and (not evex or w < 32)) or (op == 'psra' and w == 64 and not evex):
                        continue
                    for mode in ('imm', 'uniform', 'variable'):
                        if mode == 'uniform' and rotate:
                            continue
                        if mode == 'variable' and not (evex or (modern and w >= 32)):
                            continue
                        counts = [3, w, 0, w + 1] * n if mode == 'variable' else [3] * n
                        result = []
                        for x, sx, c in zip(a, signed, counts):
                            k = (c if op == 'prol' else -c) % w
                            result.append(
                                {
                                    'psll': x << c,
                                    'psrl': x >> c,
                                    'psra': sx >> c,
                                    'prol': (x << k) | (x >> (w - k)),
                                    'pror': (x << k) | (x >> (w - k)),
                                }[op]
                            )
                        other = None if mode == 'imm' else [3] if mode == 'uniform' else counts[:n]
                        if mode == 'imm' and not modern:
                            yield Vector(
                                load(reg(size, 0), size, pack(a, w), transfer(size)),
                                ins(op + suffix, '', reg(size, 0), 3),
                                compare(reg(size, 0), size, pack(result, w), transfer(size)),
                                1,
                            )
                        else:
                            yield case(
                                kind,
                                size,
                                op + ('v' if mode == 'variable' else '') + suffix,
                                w,
                                a,
                                result,
                                other,
                                3 if mode == 'imm' else None,
                            )
            if w == 8:
                control = [((i * 5 + 3) % block) | (128 if i % 7 == 0 else 0) for i in range(n)]
                yield case(
                    kind,
                    size,
                    'pshufb',
                    w,
                    a,
                    [0 if y & 128 else a[i // block * block + y] for i, y in enumerate(control)],
                    control,
                )
                shifted = [
                    v
                    for i in range(0, n, block)
                    for v in (b[i : i + block] + a[i : i + block])[3 : 3 + block]
                ]
                yield case(kind, size, 'palignr', w, a, shifted, b, 3)
                if not mm:
                    for op, amount in [('pslldq', -3), ('psrldq', 3)]:
                        result = [a[i + amount] if 0 <= i % block + amount < block else 0 for i in range(n)]
                        if modern:
                            yield case(kind, size, op, w, a, result, imm=3)
                        else:
                            yield Vector(
                                load('xmm0', size, pack(a, w), transfer(size)),
                                ins(op, '', 'xmm0', 3),
                                compare('xmm0', size, pack(result, w), transfer(size)),
                                1,
                            )
            if w == 16 or (w == 32 and not mm):
                for op in ['pshufw'] if mm else ['pshuflw', 'pshufhw'] if w == 16 else ['pshufd']:
                    result = a[:]
                    for i in range(4 if op == 'pshufhw' else 0, n, block):
                        result[i : i + 4] = reversed(a[i : i + 4])
                    yield case(kind, size, op, w, a, result, imm=27)
            if not mm and w >= 32:
                for odd in range(2 if w == 32 else 1):
                    yield case(
                        kind,
                        size,
                        ('movsldup', 'movshdup')[odd] if w == 32 else 'movddup',
                        w,
                        a,
                        [a[(i & ~1) + odd] for i in range(n)],
                    )
                fp = 'ps' if w == 32 else 'pd'
                c = 0x39
                indexes = [
                    i // block * block + ((c >> ((i % 4) * 2)) & 3 if w == 32 else (c >> i) & 1)
                    for i in range(n)
                ]
                yield case(
                    kind,
                    size,
                    'shuf' + fp,
                    w,
                    a,
                    [(a if i % block < block // 2 else b)[k] for i, k in enumerate(indexes)],
                    b,
                    c,
                )
                if modern:
                    yield case(kind, size, 'permil' + fp, w, a, [a[k] for k in indexes], imm=c)
                    yield case(
                        kind,
                        size,
                        'permil' + fp,
                        w,
                        a,
                        [a[i // block * block + (y % 4 if w == 32 else y // 2 % 2)] for i, y in enumerate(b)],
                        b,
                    )
            if not mm and not evex and w >= 16:
                for op in {
                    16: ['pblendw'],
                    32: ['blendps'] + (['pblendd'] if modern else []),
                    64: ['blendpd'],
                }[w]:
                    c = 0x95
                    yield case(
                        kind,
                        size,
                        op,
                        w,
                        a,
                        [y if c >> (i % 8) & 1 else x for i, (x, y) in enumerate(zip(a, b))],
                        b,
                        c,
                    )
            if evex or (modern and size == 256 and w >= 32):
                for suffix2 in [suffix] + ({32: ['ps'], 64: ['pd']}.get(w, [])):
                    if (evex and (w < 32 or size >= 256)) or (not evex and w == 32):
                        yield case(kind, size, 'perm' + suffix2, w, a, [b[x % n] for x in a], b)
                    if w == 64 and size >= 256:
                        yield case(
                            kind,
                            size,
                            'perm' + suffix2,
                            w,
                            a,
                            [a[i // 4 * 4 + 3 - i % 4] for i in range(n)],
                            imm=27,
                        )
                    if evex:
                        d = sample(size, w, 91)
                        for op, indices, first in [('permi2', d, a), ('permt2', a, d)]:
                            yield case(
                                kind,
                                size,
                                op + suffix2,
                                w,
                                a,
                                [(first + b)[x % (2 * n)] for x in indices],
                                b,
                                third=d,
                            )
