"""Compare every CL count against GNU and a Python ring model, including partial writes."""
from execution import probe
from scalar import ins, mov

SEED = 0xAB78D3269F4AB681


def expected(op, width):
    mask = (1 << width) - 1
    through = op in ('rcl', 'rcr')
    left = op in ('rol', 'rcl')
    bits = width + int(through)
    output = bytearray()
    for incoming in (0, 1):
        ring = (SEED & mask) | ((incoming if through else 0) << width)
        for count in range(256):
            amount = count & (63 if width == 64 else 31)
            shift = (amount if left else -amount) % bits
            rotated = (ring << shift) | (ring >> (bits - shift))
            result = rotated & mask
            if not amount:
                carry = incoming
            elif through:
                carry = (rotated >> width) & 1
            else:
                carry = result & 1 if left else result >> (width - 1)
            # A 32-bit write zeroes the high half even at masked count zero.
            if width < 32:
                result |= SEED & ~mask
            output.extend(result.to_bytes(8, 'little'))
            output.append(carry)
    return output.decode('latin-1')


def program(op, width, dialect):
    suffix, acc = {8: ('b', 'al'), 16: ('w', 'ax'), 32: ('l', 'eax'), 64: ('q', 'rax')}[width]
    lines = ['.text', '.globl main', 'main:']
    if dialect:
        lines.append('.intel_syntax noprefix')
    lines.append(ins('push', 'q', 'rbp')[dialect])
    for incoming, flag in enumerate(('clc', 'stc')):
        label = f'.Lcount{incoming}'
        lines.extend([mov('ecx', 0)[dialect], label + ':', ins('movabs', 'q', 'rax', SEED)[dialect],
                      flag, ins(op, suffix, acc, 'cl')[dialect], ins('setc', '', 'dl')[dialect]])
        # Preserve caller-saved registers across putchar and align each call.
        for index in range(9):
            for reg in ('rcx', 'rdx', 'rax', 'rax'):
                lines.append(ins('push', 'q', reg)[dialect])
            byte = 'dl' if index == 8 else 'al'
            lines.extend([(f'movzbl %{byte}, %edi', f'movzx edi, {byte}')[dialect], 'call putchar'])
            for reg in ('rax', 'rax', 'rdx', 'rcx'):
                lines.append(ins('pop', 'q', reg)[dialect])
            if index < 7:
                lines.append(ins('shr', 'q', 'rax', 8)[dialect])
        lines.extend([ins('inc', 'l', 'ecx')[dialect], ins('cmp', 'l', 'ecx', 256)[dialect], 'jne ' + label])
    lines.extend([ins('xor', 'l', 'eax', 'eax')[dialect], ins('pop', 'q', 'rbp')[dialect], 'ret'])
    return '\n'.join(lines) + '\n'


def main():
    for op in ('rol', 'ror', 'rcl', 'rcr'):
        for width in (8, 16, 32, 64):
            output = expected(op, width)
            for dialect in (0, 1):
                result = probe(program(op, width, dialect), 0, {'stdin': '', 'stdout': output})
                for stage in ('build', 'zx', 'export', 'native'):
                    if result.get(stage) != 0:
                        raise ValueError((op, width, dialect, stage, result.get(stage)))
                for backend in ('zx', 'native'):
                    actual = result[backend + '_output']
                    if actual != output:
                        pos = next((i for i, (a, b) in enumerate(zip(actual, output)) if a != b),
                                   min(len(actual), len(output)))
                        raise ValueError((op, width, dialect, backend, 'carry/count/byte',
                                          pos // 2304, pos // 9 % 256, pos % 9))
            print(op, width, 'all CL counts and both carry inputs match in both syntaxes', flush=True)


if __name__ == '__main__':
    main()
