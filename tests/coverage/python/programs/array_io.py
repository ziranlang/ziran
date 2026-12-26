# Covers: stdlib.array
# Calls: stdlib.array.array.byteswap stdlib.array.array.fromfile stdlib.array.array.tobytes stdlib.array.array.tofile stdlib.copy.copy stdlib.copy.deepcopy
from array import array
from io import BytesIO
from copy import copy, deepcopy

a = array('H', [1, 256, 65535, 513])
print(a, bytes(a), a.tobytes())
a.byteswap()
print(a, bytes(a))
b = copy(a)
c = deepcopy(a)
a.reverse()
print(b, c, a, a == c)
f = BytesIO()
a.tofile(f)
f.seek(0)
v = array('H')
v.fromfile(f, 2)
print(v, f.tell())
try:
    v.fromfile(f, 3)
except EOFError as error:
    print(v, str(error))
