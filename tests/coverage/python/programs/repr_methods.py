# Covers: stdlib.reprlib
# Calls: stdlib.reprlib.Repr.repr_array stdlib.reprlib.Repr.repr_deque stdlib.reprlib.Repr.repr_dict stdlib.reprlib.Repr.repr_frozenset stdlib.reprlib.Repr.repr_instance stdlib.reprlib.Repr.repr_int stdlib.reprlib.Repr.repr_list stdlib.reprlib.Repr.repr_set stdlib.reprlib.Repr.repr_str stdlib.reprlib.Repr.repr_tuple
import array
import collections
import reprlib

class Label:
    def __repr__(self):
        return 'wrapped label'

r = reprlib.Repr(maxlist=1, maxlong=6, maxstring=8, maxother=9, maxarray=2, maxdeque=2)
for level in (0, 1, 2):
    print(r.repr_int(123456789, level), r.repr_str('abcdefghij', level))
    print(r.repr_list([[1, 2], 3], level), r.repr_tuple((1,), level))
    print(r.repr_set({3, 2, 1}, level), r.repr_frozenset(frozenset([1, 2]), level))
    print(r.repr_dict({'z': 3, 'a': [1, 2]}, level), r.repr_instance(Label(), level))
    print(r.repr_deque(collections.deque([1, 2, 3]), level))
    print(r.repr_array(array.array('b', [1, 2, 3]), level))
