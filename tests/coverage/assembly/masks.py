"""Observe full AVX-512 mask results through a register equality check."""

from lanes import SUFFIX, reg, sample, transfer
from packed import compare, load, pack
from scalar import Vector, check_register, ins


def readback(expected):
    return [ins('kmovq', '', 'rax', 'k1'), *check_register(expected)]


def mask_vectors():
    for w, suffix in SUFFIX.items():
        mask = (1 << w) - 1
        x, y = 0xA75127F9D5226B87 & mask, 0xFE778899BEDC3E4A & mask
        poison = [ins('movabs', 'q', 'rdx', 0x937BF19E82D35A22), ins('kmovq', '', 'k1', 'rdx')]
        setup = poison + [
            ins('movabs', 'q', 'rax', x),
            ins('kmovq', '', 'k2', 'rax'),
            ins('movabs', 'q', 'rcx', y),
            ins('kmovq', '', 'k3', 'rcx'),
        ]
        for op, result in [
            ('kand', x & y),
            ('kandn', ~x & y),
            ('kor', x | y),
            ('kxor', x ^ y),
            ('kxnor', ~(x ^ y)),
            ('kadd', x + y),
        ]:
            yield Vector(setup, ins(op + suffix, '', 'k1', 'k2', 'k3'), readback(result & mask), 1)
        for op, result in [('kshiftl', x << 3), ('kshiftr', x >> 3)]:
            yield Vector(setup, ins(op + suffix, '', 'k1', 'k2', 3), readback(result & mask), 1)
        for op, result in [('kmov', x), ('knot', ~x)]:
            yield Vector(setup, ins(op + suffix, '', 'k1', 'k2'), readback(result & mask), 1)
        for op in ('ktest', 'kortest'):
            test = [ins('knot' + suffix, '', 'k3', 'k2'), ins('test', 'q', 'rax', 'rax')]
            yield Vector(
                setup + test,
                ins(op + suffix, '', 'k2', 'k3'),
                [
                    ins('setc', '', 'al'),
                    ins('setz', '', 'dl'),
                    ins('shl', 'b', 'dl', 1),
                    ins('or', 'b', 'al', 'dl'),
                ],
                2 if op == 'ktest' else 1,
            )
        acc = 'rax' if w == 64 else 'eax'
        yield Vector(setup, ins('kmov' + suffix, '', 'k1', acc), readback(x), 1)
        yield Vector(setup, ins('kmov' + suffix, '', acc, 'k3'), check_register(y), 1)
        if w > 8:
            result = ((x << (w // 2)) & mask) | (y % (1 << (w // 2)))
            yield Vector(
                setup, ins('kunpck' + SUFFIX[w // 2] + suffix, '', 'k1', 'k2', 'k3'), readback(result), 1
            )
        for size in (128, 256, 512):
            a, b = sample(size, w, 39), sample(size, w, 72)
            b[0] = a[0]
            b[1] = 0
            first, second = reg(size, 1), reg(size, 2)
            setup = (
                poison
                + load(first, size, pack(a, w), transfer(size))
                + load(second, size, pack(b, w), transfer(size))
            )
            sign = 1 << (w - 1)
            for op, fn in [
                ('vpcmpeq', lambda x, y: x == y),
                ('vpcmpgt', lambda x, y, sign=sign: (x ^ sign) > (y ^ sign)),
                ('vptestm', lambda x, y: bool(x & y)),
                ('vptestnm', lambda x, y: not x & y),
                ('vpcmp', lambda x, y, sign=sign: (x ^ sign) <= (y ^ sign)),
                ('vpcmpu', lambda x, y: x <= y),
            ]:
                result = sum(int(fn(x, y)) << i for i, (x, y) in enumerate(zip(a, b)))
                control = [2] if op in ('vpcmp', 'vpcmpu') else []
                yield Vector(setup, ins(op + suffix, '', 'k1', first, second, *control), readback(result), 1)
            expected = sum(int(x >= sign) << i for i, x in enumerate(a))
            yield Vector(setup, ins('vpmov' + suffix + '2m', '', 'k1', first), readback(expected), 1)
            result = pack([-(x >= sign) for x in a], w)
            yield Vector(
                [ins('movabs', 'q', 'rax', expected), ins('kmovq', '', 'k1', 'rax')],
                ins('vpmovm2' + suffix, '', first, 'k1'),
                compare(first, size, result, transfer(size)),
                1,
            )
