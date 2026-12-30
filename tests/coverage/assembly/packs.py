"""Saturating conversions, paired lane arithmetic and double shifts."""

from lanes import MODES, SUFFIX, case, sample


def signed(x, w):
    return x - (1 << w) if x >> (w - 1) else x


def clamp(x, w, unsigned=False):
    high = 1 << (w if unsigned else w - 1)
    return max(0 if unsigned else -high, min(high - 1, x))


def pack_vectors():
    for kind, size in MODES:
        evex = kind == 'evex'
        mm = kind == 'mmx'
        for w, suffix in SUFFIX.items():
            n = size // w
            a, b = sample(size, w, 97), sample(size, w, 199)
            sa, sb = ([signed(x, w) for x in row] for row in (a, b))
            if evex:
                yield case(kind, size, 'popcnt' + suffix, w, a, [x.bit_count() for x in a])
                if w >= 32:
                    yield case(kind, size, 'plzcnt' + suffix, w, a, [w - x.bit_length() for x in a])
                if w >= 16:
                    for op in ('pshld', 'pshrd'):
                        for variable in (False, True):
                            counts = [(i * 5 + 3) % w for i in range(n)] if variable else [3] * n
                            result = [
                                (x << c) | (y >> (w - c)) if op == 'pshld' else (x >> c) | (y << (w - c))
                                for x, y, c in zip(a, b, counts)
                            ]
                            if variable:
                                yield case(kind, size, op + 'v' + suffix, w, b, result, counts, third=a)
                            else:
                                yield case(kind, size, op + suffix, w, a, result, b, 3)
                for out in SUFFIX:
                    if out >= w:
                        continue
                    dest = max(128, n * out)
                    for prefix, result in [
                        ('pmov', a),
                        ('pmovs', [clamp(x, out) for x in sa]),
                        ('pmovus', [clamp(x, out, True) for x in a]),
                    ]:
                        yield case(
                            kind,
                            dest,
                            prefix + suffix + SUFFIX[out],
                            w,
                            a,
                            result + [0] * (dest // out - n),
                            src=size,
                            out=out,
                        )
            if w in (16, 32):
                block = min(128, size) // w
                for unsigned in (True, False):
                    if mm and unsigned and w == 32:
                        continue
                    op = ('packus' if unsigned else 'packss') + suffix + SUFFIX[w // 2]
                    result = [
                        clamp(x, w // 2, unsigned)
                        for i in range(0, n, block)
                        for row in (sa, sb)
                        for x in row[i : i + block]
                    ]
                    yield case(kind, size, op, w, a, result, b, out=w // 2)
                if not evex:
                    for op, sign in [('phadd', 1), ('phsub', -1)]:
                        values = [
                            row[j] + sign * row[j + 1]
                            for i in range(0, n, block)
                            for row in (sa, sb)
                            for j in range(i, i + block, 2)
                        ]
                        yield case(kind, size, op + suffix, w, a, values, b)
                        if w == 16:
                            yield case(kind, size, op + 'sw', w, a, [clamp(x, w) for x in values], b)
            if w == 8:
                result = [sum(abs(a[j] - b[j]) for j in range(i, i + 8)) for i in range(0, n, 8)]
                yield case(kind, size, 'psadbw', w, a, result, b, out=64)
            if w in (8, 16):
                prod = [x * y for x, y in zip(a if w == 8 else sa, sb)]
                result = [sum(prod[i : i + 2]) for i in range(0, n, 2)]
                if w == 8:
                    result = [clamp(x, 16) for x in result]
                yield case(kind, size, 'pmaddubsw' if w == 8 else 'pmaddwd', w, a, result, b, out=2 * w)
                if w == 16:
                    yield case(kind, size, 'pmulhrsw', w, a, [(x + 16384) >> 15 for x in prod], b)
            if w == 32:
                yield case(kind, size, 'pmuludq', w, a, [x * y for x, y in zip(a[::2], b[::2])], b, out=64)
                if not mm:
                    yield case(
                        kind, size, 'pmuldq', w, a, [x * y for x, y in zip(sa[::2], sb[::2])], b, out=64
                    )
            if kind in ('evex', 'vex') and w in (32, 64):
                if w == 32 or size >= 256:
                    yield case(
                        kind, size, 'broadcastss' if w == 32 else 'broadcastsd', w, a, [a[0]] * n, src=128
                    )
                if evex and w == 32:
                    for tag in ('i', 'f'):
                        if size >= 256 or tag == 'i':
                            yield case(
                                kind, size, 'broadcast' + tag + '32x2', w, a, a[:2] * (n // 2), src=128
                            )
                if size >= 256 and w == 64:
                    for tag in ('i', 'f'):
                        for unit in (128, 256):
                            if size <= unit:
                                continue
                            length = unit // 64
                            for code in [f'32x{unit // 32}', f'64x{unit // 64}'] if evex else ['128']:
                                yield case(
                                    kind,
                                    size,
                                    'insert' + tag + code,
                                    w,
                                    a,
                                    a[:length] + b[:length] + a[2 * length :],
                                    b[:length],
                                    1,
                                )
                                yield case(
                                    kind,
                                    unit,
                                    'extract' + tag + code,
                                    w,
                                    a,
                                    a[length : 2 * length],
                                    imm=1,
                                    src=size,
                                )
