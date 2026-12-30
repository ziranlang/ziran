"""Exact binary fractions make lane rounding and FMA order independently checkable."""

import math
import operator
import struct

from lanes import MODES, case


def bits(value, width):
    return int.from_bytes(struct.pack('<f' if width == 32 else '<d', value), 'little')


def float_vectors():
    for kind, size in MODES[1:]:
        for w in (32, 64):
            n = size // w
            a = [(-1) ** i * (3 + i) for i in range(n)]
            b = [2 ** (i % 3 + 1) for i in range(n)]
            d = [11 - 2 * i for i in range(n)]

            def encode(values, width=w):
                return [bits(x, width) for x in values]

            for scalar in [False, True] if size == 128 else [False]:
                suffix = ('s' if scalar else 'p') + ('s' if w == 32 else 'd')
                for op, func in [
                    ('add', operator.add),
                    ('sub', operator.sub),
                    ('mul', operator.mul),
                    ('div', operator.truediv),
                    ('min', min),
                    ('max', max),
                    ('addsub', operator.add),
                    ('sqrt', None),
                ]:
                    if op == 'addsub' and (scalar or kind == 'evex'):
                        continue
                    if op == 'sqrt':
                        squares = [(i + 2) ** 2 for i in range(n)]
                        roots = list(map(math.sqrt, squares))
                        if scalar:
                            yield case(
                                kind,
                                size,
                                op + suffix,
                                w,
                                encode(a),
                                encode(roots[:1] + a[1:]),
                                encode(squares),
                            )
                        else:
                            yield case(kind, size, op + suffix, w, encode(squares), encode(roots))
                        continue
                    rhs = [4, *b[1:]] if scalar and op == 'max' else b
                    result = [
                        x - y if op == 'addsub' and not i % 2 else func(x, y)
                        for i, (x, y) in enumerate(zip(a, rhs))
                    ]
                    yield case(
                        kind,
                        size,
                        op + suffix,
                        w,
                        encode(a),
                        encode(result[:1] + a[1:] if scalar else result),
                        encode(rhs),
                    )
                if kind == 'sse':
                    continue
                for order, left, right, addend in [('132', d, b, a), ('213', a, d, b), ('231', a, b, d)]:
                    for name in ('fmadd', 'fmsub', 'fnmadd', 'fnmsub', 'fmaddsub', 'fmsubadd'):
                        if scalar and len(name) > 6:
                            continue
                        result = []
                        for i, (x, y, z) in enumerate(zip(left, right, addend)):
                            minus = (
                                not i % 2
                                if name == 'fmaddsub'
                                else i % 2
                                if name == 'fmsubadd'
                                else name.endswith('sub')
                            )
                            result.append((-x if name.startswith('fn') else x) * y + (-z if minus else z))
                        yield case(
                            kind,
                            size,
                            name + order + suffix,
                            w,
                            encode(a),
                            encode(result[:1] + d[1:] if scalar else result),
                            encode(b),
                            third=encode(d),
                        )
