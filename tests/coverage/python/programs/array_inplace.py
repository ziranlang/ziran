# Covers: stdlib.array
# Calls: stdlib.array.array.fromlist
from array import array

v = array('b', [1, 2, 3])
alias = v
v += array('b', [4, 5])
v *= 2
print(v is alias, alias)
del v[1::3]
print(v)
del v[::-2]
print(v)
try:
    v.fromlist([17, 600])
except OverflowError as exc:
    print(v, str(exc))
v *= 0
print(v, alias)
