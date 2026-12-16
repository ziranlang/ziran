# Covers: stdlib.array
from array import array as A

for code in 'bBhHiIlLqQ':
    bits = 8 * A(code).itemsize - (1 if code.islower() else 0)
    for value in (-2**bits - 1 if code.islower() else -1, 2**bits):
        try:
            A(code, [value])
        except OverflowError as error:
            print(code, type(error).__name__, str(error))

for make in (lambda: A('z'), lambda: A(''), lambda: A(2), lambda: A('i', 'bad'),
             lambda: A('h', b'1'), lambda: A('f').fromunicode('x'),
             lambda: A('i').tounicode(), lambda: A('I').pop(),
             lambda: A('i').index(1), lambda: A('i').remove(1),
             lambda: A('i').extend(A('b')), lambda: A('i') + A('b'),
             lambda: A('i').fromlist((1, 2)), lambda: A('i').frombytes('a'),
             lambda: A('i')[3]):
    try:
        print(make())
    except (IndexError, TypeError, ValueError) as error:
        print(type(error).__name__, error)
