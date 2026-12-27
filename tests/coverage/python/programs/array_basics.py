# Covers: stdlib.array stdlib.array.ArrayType stdlib.array.typecodes
import array
from array import array as A

print(array.typecodes, A is array.ArrayType, A.__name__, A.__module__)
for code in array.typecodes:
    a = array.ArrayType(code, 'ab😀' if code in 'uw' else [0, 1, 42])
    print(code, a.itemsize, len(a), a, repr(a[::-1]), a.tobytes())
