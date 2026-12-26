# Covers: stdlib.reprlib
# Calls: stdlib.reprlib.Repr stdlib.reprlib.Repr.repr stdlib.reprlib.Repr.repr1
from reprlib import Repr

r = Repr(maxlevel=2, maxdict=2, maxlist=2, maxtuple=1, maxstring=10, maxlong=8,
         maxother=6, fillvalue='~')
print(r.repr([1, [2, [3]], 4]), r.repr((1, 2)))
print(r.repr({'b': 'ABCDEFGHIJKLM', 'c': [], 'a': {'key': {'deep': 1}}}))
print(r.repr(123456789012345678901234567890), r.repr(-987654321))
for text in ['ab', 'abcdefgh', 'abcdefghi', 'ab\ncd\tefgh', 'αβ🙂ghtijk猫xyz']:
    print(r.repr(text))
print(r.repr1((1,), 0), r.repr1([], 0), r.repr1({'k': (1,)}, 1))
cycle = []
cycle.append(cycle)
print(r.repr(cycle))
