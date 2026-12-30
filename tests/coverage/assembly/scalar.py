"""Controlled x86-64 instruction examples. Only this source runs on the host CPU."""
from dataclasses import dataclass


@dataclass(frozen=True)
class Vector:
    setup: list
    target: tuple
    observe: list
    expected: int


def ins(op, suffix='', *args):
    def att(arg):
        return f'${arg}' if isinstance(arg, int) else '%' + arg

    return ((op + suffix + ' ' + ', '.join(map(att, reversed(args)))).strip(),
            (op + ' ' + ', '.join(map(str, args))).strip())


def mov(reg, value):
    return ins('mov', 'l', reg, value)


def vectors():
    # Full and sign-extended immediates deliberately use different magnitudes.
    widths = [(8, 'b', 'al', 'dl'), (16, 'w', 'ax', 'dx'),
              (32, 'l', 'eax', 'edx'), (64, 'q', 'rax', 'rdx')]
    for width, suffix, acc, other in widths:
        for op, compute in [('add', int.__add__), ('sub', int.__sub__), ('and', int.__and__),
                            ('or', int.__or__), ('xor', int.__xor__), ('cmp', int.__sub__),
                            ('test', int.__and__), ('mov', lambda x, y: y)]:
            for dest, src in [(acc, other), (other, 23), (acc, 171 if width == 8 else 347),
                              (other, 347)]:
                if width == 8 and src == 347:
                    continue
                if op == 'mov' and isinstance(src, int) and dest == other:
                    continue
                value = 23 if isinstance(src, str) else src
                setup = [mov('eax', 45), mov('edx', 23 if isinstance(src, str) else 45)]
                result = compute(45, value)
                if op in ('cmp', 'test'):
                    observe = [ins('setb' if op == 'cmp' else 'setne', '', 'al')]
                    result = int(result < 0 if op == 'cmp' else result != 0)
                else:
                    observe = [mov('eax', 'edx')] if dest == other else []
                yield Vector(setup, ins(op, suffix, dest, src), observe, result & 255)
        for op, result in [('inc', 46), ('dec', 44), ('not', 210), ('neg', 211)]:
            yield Vector([mov('eax', 45)], ins(op, suffix, acc), [], result)
        for op in ('shl', 'shr', 'sar'):
            for count in (1, 3, 'cl'):
                amount = 2 if count == 'cl' else count
                # Exercise negative operands separately from logical shifts.
                value = -96 if op == 'sar' else 92
                result = value << amount if op == 'shl' else value >> amount
                yield Vector([ins('mov', suffix, acc, value), mov('ecx', 2)],
                             ins(op, suffix, acc, count), [], result & 255)
                if op in ('sar', 'shr'):
                    yield Vector([ins('mov', suffix, acc, -96), mov('ecx', 2)],
                                 ins(op, suffix, acc, count), [ins('sets', '', 'al')], int(op == 'sar'))
        # Make a carry out of the selected width observable even for 64-bit values.
        yield Vector([ins('mov', suffix, acc, -1), mov('edx', 1)], ins('add', suffix, acc, other),
                     [ins('setc', '', 'al')], 1)
        yield Vector([ins('mov', suffix, acc, 0), mov('edx', 1)], ins('sub', suffix, acc, other),
                     [ins('setc', '', 'al')], 1)
        yield Vector([mov('eax', 12), mov('edx', 47)], ins('xchg', suffix, acc, other),
                     [ins('sub', 'l', 'eax', 'edx')], 35)
        if width == 8:
            continue
        for args, product in [((acc, other), 63), ((acc, other, 5), 45), ((acc, other, 313), 2817)]:
            yield Vector([mov('eax', 7), mov('edx', 9)], ins('imul', suffix, *args), [], product & 255)
        yield Vector([mov('ecx', 13), mov('edx', 3)],
                     (f'lea{suffix} 7(%rcx,%rdx,4), %{acc}', f'lea {acc}, [rcx+rdx*4+7]'), [], 32)
        for src_width, src_suffix, _, src in widths:
            if src_width >= width or src_width > 16:
                continue
            for kind in ('s', 'z'):
                target = (f'mov{kind}{src_suffix}{suffix} %{src}, %{acc}', f'mov{kind}x {acc}, {src}')
                yield Vector([mov('edx', -1), mov('eax', 0)], target,
                             [ins('shr', suffix, acc, src_width)], 255 if kind == 's' else 0)
    yield Vector([mov('edx', -1)], ('movslq %edx, %rax', 'movsxd rax, edx'),
                 [ins('shr', 'q', 'rax', 32)], 255)
    yield Vector([], ('movabsq $4294967339, %rax', 'movabs rax, 4294967339'),
                 [ins('shr', 'q', 'rax', 32)], 1)
    yield from conditions(widths)
    yield from control()


def conditions(widths):
    # Pairs of CMP operands yielding true and false for each condition, respectively.
    for positive, inverse, yes, no in [
        ('o', 'no', (-2147483648, 1), (4, 2)), ('b', 'ae', (2, 4), (4, 2)),
        ('e', 'ne', (3, 3), (3, 2)), ('be', 'a', (4, 4), (4, 3)),
        ('s', 'ns', (-3, 1), (4, 1)), ('p', 'np', (4, 1), (3, 1)),
        ('l', 'ge', (-2, 3), (5, 3)), ('le', 'g', (3, 3), (5, 3)),
    ]:
        for cc, truth in [(positive, True), (inverse, False)]:
            for (left, right), taken in [(yes, truth), (no, not truth)]:
                setup = [mov('eax', 19), mov('edx', 71), mov('ecx', left), ins('cmp', 'l', 'ecx', right)]
                yield Vector(setup, ins('set' + cc, '', 'al'), [], int(taken))
                for _, suffix, acc, other in widths[1:]:
                    yield Vector(setup, ins('cmov' + cc, suffix, acc, other), [], 71 if taken else 19)
                branch = 'j' + cc + ' .Lend@'
                yield Vector(setup, (branch, branch), [mov('eax', 71), ('.Lend@:',) * 2], 19 if taken else 71)


def control():
    for op in ('jmp', 'jrcxz', 'jecxz', 'loop'):
        for counter in ([0] if op == 'jmp' else [0, 1]):
            take = op == 'jmp' or counter == 0
            yield Vector([mov('eax', 23), mov('ecx', counter)], (op + ' .Lend@',) * 2,
                         [mov('eax', 41), ('.Lend@:',) * 2], 23 if take else 41)
    for op in ['nop', 'endbr64']:
        yield Vector([mov('eax', 39)], (op, op), [], 39)
    for arg in ['rdx', 43, 317]:
        yield Vector([mov('edx', 55)], ins('push', 'q', arg), [ins('pop', 'q', 'rax')],
                     55 if arg == 'rdx' else arg & 255)
    yield Vector([ins('push', 'q', 62)], ins('pop', 'q', 'rax'), [], 62)
    yield Vector([mov('eax', 19)], ('call .Lfn@',) * 2,
                 [('jmp .Lend@',) * 2, ('.Lfn@:',) * 2, ins('add', 'l', 'eax', 5),
                  ('ret',) * 2, ('.Lend@:',) * 2], 24)
    yield Vector([mov('eax', 43), ('call .Lfn@',) * 2, ins('add', 'l', 'eax', 6),
                  ('jmp .Lend@',) * 2, ('.Lfn@:',) * 2], ('ret',) * 2, [('.Lend@:',) * 2], 49)
    yield Vector([ins('push', 'q', 'rbp'), ins('mov', 'q', 'rbp', 'rsp'), ins('push', 'q', 9)],
                 ('leave',) * 2, [mov('eax', 61)], 61)
    yield Vector([mov('eax', 39)], ('xchgw %ax, %ax', 'xchg ax, ax'), [], 39)
    for suffix, size in [('w', 'word'), ('l', 'dword'), ('q', 'qword')]:
        yield Vector([mov('eax', 39)], (f'nop{suffix} (%rax)', f'nop {size} ptr [rax]'), [], 39)
    # A displacement beyond 127 forces the near forms in both GNU syntaxes.
    for test in conditions([]):
        if test.target[0].startswith('j'):
            yield Vector(test.setup, test.target, [('nop', 'nop')] * 128 + test.observe, test.expected)
    yield Vector([mov('eax', 71)], ('jmp .Lend@',) * 2,
                 [('nop', 'nop')] * 128 + [mov('eax', 13), ('.Lend@:',) * 2], 71)
