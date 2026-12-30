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
    for suffix, left, right in [('w', 'cx', 'dx'), ('l', 'ecx', 'edx'), ('q', 'rcx', 'rdx')]:
        # Avoid the accumulator-only short encoding. Check both exchanged values.
        yield Vector([mov('ecx', 12), mov('edx', 47)], ins('xchg', suffix, right, left),
                     [mov('eax', 'ecx'), ins('sub', 'l', 'eax', 'edx')], 35)
    yield Vector([mov('edx', -17), mov('eax', 0)], ('movsxd %edx, %eax', 'movsxd eax, edx'), [], 239)
    yield from boundaries(widths)
    for op in ('movsx', 'movzx'):
        yield Vector([mov('eax', 0), mov('edx', -513)], ins(op, '', 'ax', 'dx'),
                     [ins('shr', 'l', 'eax', 8)], 253)
    for _, suffix, acc, _ in widths:
        for op in ('inc', 'dec'):
            yield Vector([mov('eax', 47), ins('cmp', 'l', 'eax', 48)], ins(op, suffix, acc),
                         [ins('setc', '', 'al')], 1)
    yield Vector([mov('eax', 0x12345678)], ins('mov', 'b', 'ah', 43),
                 [ins('shr', 'l', 'eax', 8)], 43)
    yield Vector([ins('mov', 'q', 'rax', -1)], ins('mov', 'l', 'eax', 43),
                 [ins('shr', 'q', 'rax', 32)], 0)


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


def observe_flags():
    # Snapshot all five flags before any observation arithmetic changes them.
    flags = [('c', 'al'), ('o', 'cl'), ('z', 'dl'), ('s', 'sil'), ('p', 'dil')]
    observe = [ins('set' + cc, '', reg) for cc, reg in flags]
    for bit, (_, reg) in enumerate(flags[1:], 1):
        observe += [ins('shl', 'b', reg, bit), ins('or', 'b', 'al', reg)]
    return observe


def flag_byte(result, sign, carry, overflow):
    bits = [carry, overflow, result == 0, bool(result & sign), (result & 255).bit_count() % 2 == 0]
    return sum(int(value) << bit for bit, value in enumerate(bits))


def boundaries(widths):
    observe = observe_flags()
    for width, suffix, acc, other in widths:
        sign = 1 << (width - 1)
        mask = 2 * sign - 1
        for op, left, right in [('add', sign - 1, 1), ('add', -1, 1), ('sub', -sign, 1),
                                ('sub', 0, 1), ('cmp', -sign, 1), ('cmp', -1, -1),
                                ('test', -1, -sign), ('xor', -1, -1)]:
            if op in ('add', 'sub', 'cmp'):
                delta = right if op == 'add' else -right
                result = left + delta
                overflow = not -sign <= result < sign
                carry = ((left & mask) + (right & mask) > mask if op == 'add'
                         else (left & mask) < (right & mask))
            else:
                result = left & right if op == 'test' else left ^ right
                overflow = carry = False
            result &= mask
            setup = [ins('mov', suffix, acc, left), ins('mov', suffix, other, right)]
            yield Vector(setup, ins(op, suffix, acc, other), observe,
                         flag_byte(result, sign, carry, overflow))
        # Masking a CL count to zero preserves the incoming flags and operand.
        for op in ('shl', 'shr', 'sar'):
            setup = [mov('eax', 37), mov('ecx', 64 if width == 64 else 32), ins('cmp', 'l', 'eax', 38)]
            yield Vector(setup, ins(op, suffix, acc, 'cl'),
                         [ins('setc', '', 'dl'), ins('add', 'b', 'al', 'dl')], 38)
        if width >= 16:
            # IMUL defines CF and OF, but leaves the other arithmetic flags undefined.
            for multiplier in (-1, 1):
                yield Vector([ins('mov', suffix, acc, -sign), ins('mov', suffix, other, multiplier)],
                             ins('imul', suffix, acc, other),
                             [ins('setc', '', 'al'), ins('seto', '', 'dl'), ins('add', 'b', 'al', 'dl')],
                             2 if multiplier == -1 else 0)


def direction_vectors():
    # GAS defaults to the other ModRM direction for two registers. The prefix
    # selects the load opcode without introducing a memory operand.
    for suffix, acc, other in [('b', 'al', 'dl'), ('w', 'ax', 'dx'),
                               ('l', 'eax', 'edx'), ('q', 'rax', 'rdx')]:
        for op, expected in [('add', 68), ('sub', 22), ('and', 45 & 23), ('or', 45 | 23),
                             ('xor', 45 ^ 23), ('mov', 23), ('cmp', 1)]:
            target = tuple('{load} ' + text for text in ins(op, suffix, acc, other))
            observe = [ins('seta', '', 'al')] if op == 'cmp' else []
            yield Vector([mov('eax', 45), mov('edx', 23)], target, observe, expected)
    yield Vector([mov('eax', 39)], ('rex.W nop',) * 2, [], 39)


def store_vectors():
    # The immediate-to-r/m opcodes use a real stack slot. Avoid spills across
    # putchar and restore RSP before the next call.
    for suffix, size in [('b', 'byte'), ('w', 'word'), ('l', 'dword')]:
        target = (f'mov{suffix} $43, (%rsp)', f'mov {size} ptr [rsp], 43')
        yield Vector([ins('push', 'q', 0)], target, [ins('pop', 'q', 'rax')], 43)


def carry_vectors():
    # Use only baseline x86-64 operations. CMP makes the incoming carry explicit.
    for width, suffix, acc, other in [(8, 'b', 'al', 'dl'), (16, 'w', 'ax', 'dx'),
                                      (32, 'l', 'eax', 'edx'), (64, 'q', 'rax', 'rdx')]:
        sign = 1 << (width - 1)
        mask = 2 * sign - 1
        for op, direction in [('adc', 1), ('sbb', -1)]:
            combinations = [(acc, other), (other, 23), (acc, 171 if width == 8 else 347)]
            if width > 8:
                combinations.append((other, 347))
            for dest, src in combinations:
                right = 23 if src == other else src
                setup = [mov('eax', 45), mov('edx', 23 if src == other else 45),
                         mov('ecx', 0), ins('cmp', 'l', 'ecx', 1)]
                observe = [mov('eax', 'edx')] if dest == other else []
                expected = (45 + direction * (right + 1)) & 255
                target = ins(op, suffix, dest, src)
                yield Vector(setup, target, observe, expected)
                if src == other:
                    yield Vector(setup, tuple('{load} ' + text for text in target), observe, expected)
            # Use unbounded signed and unsigned arithmetic independently. In
            # particular, right + CF can equal 2**width, including for ADCQ.
            for left, right in [(0, -1), (-1, -1), (sign - 1, 0), (-sign, 0), (7, 7)]:
                for incoming in (0, 1):
                    setup = [ins('mov', suffix, acc, left), ins('mov', suffix, other, right),
                             mov('ecx', 0), ins('cmp', 'l', 'ecx', incoming)]
                    signed = left + direction * (right + incoming)
                    unsigned = (left & mask) + direction * ((right & mask) + incoming)
                    flags = flag_byte(signed & mask, sign, not 0 <= unsigned <= mask, not -sign <= signed < sign)
                    yield Vector(setup, ins(op, suffix, acc, other), observe_flags(), flags)
    for op, carry in [('clc', 0), ('stc', 1), ('cmc', 0), ('cmc', 1)]:
        # Preserve ZF, PF, SF and OF while changing CF in either direction.
        setup = [mov('eax', 1), ins('cmp', 'l', 'eax', 1 if carry else 2)]
        yield Vector(setup, (op, op), observe_flags(), flag_byte(0 if carry else 255, 128, carry, False))


def rotate_vectors():
    for width, suffix, acc in [(8, 'b', 'al'), (16, 'w', 'ax'), (32, 'l', 'eax'), (64, 'q', 'rax')]:
        mask = (1 << width) - 1
        for op in ('rol', 'ror', 'rcl', 'rcr'):
            through_carry = op in ('rcl', 'rcr')
            bits = width + int(through_carry)
            # Rotate the operand and, for RCL/RCR, the extra high carry bit.
            value = (1 << (width - 2)) | 0x25
            ring = value | (int(through_carry) << width)
            for count, amount in [(1, 1), (3, 3), ('cl', 2)]:
                shift = amount if op in ('rol', 'rcl') else bits - amount
                rotated = (ring << shift) | (ring >> (bits - shift))
                setup = [ins('mov', suffix, acc, value), mov('ecx', 2), ins('cmp', 'l', 'ecx', 3)]
                observe = []
                result = rotated & mask
                if op in ('ror', 'rcr'):
                    # The wrapped bits are at the high end after a right rotate.
                    if width > 8:
                        observe.append(ins('shr', suffix, acc, width - 8))
                    result >>= width - 8
                yield Vector(setup, ins(op, suffix, acc, count), observe, result & 255)

            # A masked-zero count preserves all flags. Only a single step
            # defines overflow. Observe CF alone on a full ring turn.
            for amount in dict.fromkeys((1, 64 if width == 64 else 32, bits)):
                setup = [ins('mov', suffix, acc, value), mov('ecx', amount),
                         ins('cmp', 'l', 'ecx', amount + 1)]
                target = ins(op, suffix, acc, 'cl')
                if (amount & (63 if width == 64 else 31)) == 1:
                    left = op in ('rol', 'rcl')
                    carry = value >> (width - 1) if left else value & 1
                    high = (value >> (width - 2)) & 1 if left else 1
                    overflow = high ^ (carry if left else value >> (width - 1))
                    yield Vector(setup, target, observe_flags(), flag_byte(255, 128, carry, overflow))
                elif amount & (63 if width == 64 else 31):
                    carry = 1 if through_carry or op == 'rol' else value >> (width - 1)
                    yield Vector(setup, target, [ins('setc', '', 'al')], carry)
                else:
                    yield Vector(setup, target, observe_flags(), flag_byte(255, 128, 1, False))


def bit_vectors():
    for width, suffix, acc, other in [(16, 'w', 'ax', 'dx'), (32, 'l', 'eax', 'edx'),
                                      (64, 'q', 'rax', 'rdx')]:
        for op, expected in [('bsf', 2), ('bsr', 6)]:
            yield Vector([mov('eax', 0), mov('edx', 68)], ins(op, suffix, acc, other), [], expected)
        for op, initial, expected in [('bt', 36, 1), ('bts', 4, 36), ('btr', 36, 4), ('btc', 36, 4)]:
            for index in (5, other):
                yield Vector([mov('eax', initial), mov('edx', 5)], ins(op, suffix, acc, index),
                             [ins('setc', '', 'al')] if op == 'bt' else [], expected)
        for op in ('bsf', 'bsr'):
            yield Vector([mov('edx', 0)], ins(op, suffix, acc, other), [ins('setz', '', 'al')], 1)
        for op in ('bt', 'bts', 'btr', 'btc'):
            for index in (width + 5, other):
                yield Vector([mov('eax', 32), mov('edx', width + 5)], ins(op, suffix, acc, index),
                             [ins('setc', '', 'al')], 1)
        value = (1 << (width - 3)) | 0xb4
        for x in (value, 0):
            for op, expected in [('popcnt', x.bit_count()), ('lzcnt', width - x.bit_length()),
                                 ('tzcnt', (x & -x).bit_length() - 1 if x else width)]:
                setup = [mov('eax', 0x55), ins('mov', suffix, other, x)]
                yield Vector(setup, ins(op, suffix, acc, other), check_register(expected), 1)
        if width >= 32:
            yield Vector([ins('mov', suffix, acc, 37 << (width - 8))], ins('bswap', suffix, acc), [], 37)


def integer_vectors():
    for width, suffix, acc, other, count in [(8, 'b', 'al', 'dl', 'cl'), (16, 'w', 'ax', 'dx', 'cx'),
                                             (32, 'l', 'eax', 'edx', 'ecx'), (64, 'q', 'rax', 'rdx', 'rcx')]:
        # A one-operand product writes the high half to AH or the D register.
        for op, expected in [('mul', 2), ('imul', 255)]:
            yield Vector([ins('mov', suffix, acc, -1), mov('ecx', 3)], ins(op, suffix, count),
                         [ins('mov', 'b', 'al', 'ah' if width == 8 else 'dl')], expected)
        # Small exact double-width dividends and nonzero divisors prevent #DE.
        for op, dividend, quotient, remainder in [('div', 47, 9, 2), ('idiv', -47, -9, -2)]:
            setup = [ins('mov', 'q', 'rax', dividend), ins('mov', 'q', 'rdx', dividend >> 63), mov('ecx', 5)]
            yield Vector(setup, ins(op, suffix, count), [ins('add', 'b', 'al', 'ah' if width == 8 else 'dl')],
                         (quotient + remainder) & 255)
        yield Vector([mov('eax', 33), mov('edx', 9)], ins('xadd', suffix, acc, other),
                     [ins('sub', 'b', 'al', 'dl')], 9)
        for initial in (13, 31):
            yield Vector([mov('eax', initial), mov('edx', 13), mov('ecx', 41)],
                         ins('cmpxchg', suffix, other, count), [ins('add', 'b', 'al', 'dl')],
                         54 if initial == 13 else 26)
        if width == 8:
            continue
        for op in ('shld', 'shrd'):
            for amount in (3, 'cl'):
                setup = [mov('eax', 43), ins('mov', suffix, other, -3), mov('ecx', 3)]
                observe = [] if op == 'shld' else [ins('shr', suffix, acc, width - 8)]
                expected = (43 << 3 | 7) & 255 if op == 'shld' else (5 << 5)
                yield Vector(setup, ins(op, suffix, acc, other, amount), observe, expected)


def check_register(expected):
    # Include the upper half of RAX, even when a 32-bit write should clear it.
    return [ins('movabs', 'q', 'r8', expected & ((1 << 64) - 1)),
            ins('cmp', 'q', 'rax', 'r8'), ins('sete', '', 'al')]


def extended_vectors():
    for att, intel, width in [('cbtw', 'cbw', 16), ('cwtl', 'cwde', 32), ('cltq', 'cdqe', 64)]:
        value = (1 << (width // 2)) - 7
        yield Vector([mov('eax', value)], (att, intel), check_register((1 << width) - 7), 1)
    for att, intel, width in [('cwtd', 'cwd', 16), ('cltd', 'cdq', 32), ('cqto', 'cqo', 64)]:
        yield Vector([ins('mov', 'q', 'rax', -7), mov('edx', 0)], (att, intel),
                     [ins('mov', 'q', 'rax', 'rdx'), *check_register((1 << width) - 1)], 1)
    # 1 - 2 sets SF, AF, PF and CF. LAHF also sets reserved bit 1.
    yield Vector([mov('eax', 1), ins('cmp', 'l', 'eax', 2)], ('lahf',) * 2,
                 [ins('mov', 'b', 'al', 'ah')], 0x97)
    yield Vector([mov('eax', 0x4100), ins('cmp', 'l', 'eax', 1)], ('sahf',) * 2,
                 [ins('setc', '', 'al'), ins('setz', '', 'dl'), ins('add', 'b', 'al', 'dl')], 2)
    for width, suffix, acc, src, count in [(16, 'w', 'ax', 'dx', 'cx'), (32, 'l', 'eax', 'edx', 'ecx'),
                                           (64, 'q', 'rax', 'rdx', 'rcx')]:
        mask = (1 << width) - 1
        value = (1 << (width - 3)) | 0xb4
        if width == 16:
            continue
        setup = [ins('mov', 'q', 'rax', -1), ins('mov', suffix, src, value)]
        for op, expected in [('blsi', 4), ('blsmsk', 7), ('blsr', value - 4)]:
            yield Vector(setup, ins(op, suffix, acc, src), check_register(expected), 1)
        # Deposit/extract use the set bits of a non-contiguous mask, low to high.
        positions = [0, 2, 6, width - 3]
        selected = sum(1 << bit for bit in positions)
        deposit = sum(((value >> i) & 1) << bit for i, bit in enumerate(positions))
        extract = sum(((value >> bit) & 1) << i for i, bit in enumerate(positions))
        for op, control, expected in [('andn', selected, ~value & selected), ('pdep', selected, deposit),
                                      ('pext', selected, extract), ('bzhi', 6, value & 63),
                                      ('bextr', (4 << 8) | 3, (value >> 3) & 15),
                                      ('shlx', width + 3, (value << 3) & mask),
                                      ('shrx', width + 3, value >> 3)]:
            yield Vector([*setup, ins('mov', suffix, count, control)], ins(op, suffix, acc, src, count),
                         check_register(expected), 1)
        yield Vector([*setup, ins('mov', suffix, src, -43), mov('ecx', width + 3)],
                     ins('sarx', suffix, acc, src, count), check_register((-43 >> 3) & mask), 1)
        yield Vector(setup, ins('rorx', suffix, acc, src, 3),
                     check_register(((value >> 3) | (value << (width - 3))) & mask), 1)
        # CF and OF start opposite so the two carry chains cannot be interchanged.
        for op, initial in [('adcx', 0), ('adox', -2147483648)]:
            yield Vector([mov('eax', 13), mov('edx', 7), mov('ecx', initial), ins('cmp', 'l', 'ecx', 1)],
                         ins(op, suffix, acc, src), check_register(21), 1)
        product = value * 19
        observe = [ins('movabs', 'q', 'r8', product & mask), ins('xor', 'q', 'rax', 'r8'),
                   ins('xor', 'q', 'rcx', product >> width), ins('or', 'q', 'rax', 'rcx'), ins('sete', '', 'al')]
        yield Vector([*setup, mov('r9d', 19)], ins('mulx', suffix, count, acc, 'r9d' if width == 32 else 'r9'),
                     observe, 1)
