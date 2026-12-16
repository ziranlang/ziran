# Covers: stdlib.array
from array import array

for code, data in [('i', list(range(10))), ('w', 'abcdefghij')]:
    for key in [slice(None), slice(2, 7), slice(7, 2), slice(None, None, 2),
                slice(None, None, -1), slice(None, None, -3), slice(8, 1, -2),
                slice(-100, 100, 3), slice(100, -100, -4), slice(0, 0, -1)]:
        value = array(code, data)
        alias = value
        result = value.__delitem__(key)
        print(code, key.start, key.stop, key.step, value.tolist(), result, alias is value)
    for key in [slice(None, None, 0), slice('x'), 100]:
        value = array(code, data)
        try:
            value.__delitem__(key)
        except (ValueError, TypeError, IndexError) as exc:
            print(type(exc).__name__, value.tolist())
