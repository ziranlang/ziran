# Covers: stdlib.array
# Calls: stdlib.array.array stdlib.array.array.append stdlib.array.array.clear stdlib.array.array.count stdlib.array.array.extend stdlib.array.array.index stdlib.array.array.insert stdlib.array.array.pop stdlib.array.array.remove stdlib.array.array.reverse stdlib.array.array.tolist
from array import array

v = array('i', [1, -2, 3])
v.append(4)
v.extend([5, 6])
v.insert(-2, 99)
v[1] = v[-1]
print(v, v.pop(), v.pop(0))
print(len(v), v.count(3), v.index(3), 4 in v, list(v))
v.remove(3)
del v[-1]
v.reverse()
print(v, v * 2, 2 * v, v + v)
v.extend(v)
print(v, v[1:4:2], v == array('b', v), v < v + v, bool(v))
v[::2] = array('i', [30, 40, 50])
v[1:3] = array('i', [12])
print(v, v.tolist())
v.clear()
print(v, bool(v))
