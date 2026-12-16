# Covers: stdlib.array
from array import array

v = array('h', [3, 5, 7, 9])
for bad in ([4, 5], array('i', [4, 5]), array('h', [1, 2, 3])):
    try:
        v[::2] = bad
    except (ValueError, TypeError) as error:
        print(str(error), v)
for attr in ('typecode', 'itemsize'):
    try:
        setattr(v, attr, 3)
    except AttributeError as error:
        print(str(error))
print(v.typecode, v.itemsize)
