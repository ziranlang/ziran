# Covers: stdlib.reprlib
# Calls: stdlib.reprlib.repr
import reprlib

print(reprlib.__all__, reprlib.__name__)
print(reprlib.repr(list(range(12))))
print(reprlib.repr({'z': 1, 'a': 2, 'b': 3, 'k': 4, 'q': 5}))
print(reprlib.repr((42,)), reprlib.repr(()))
print(reprlib.repr(set()), reprlib.repr(frozenset()))
print(reprlib.repr({9, 2, 6, 0, 1, 5, 4}), reprlib.repr(frozenset((2, 1))))
reprlib.aRepr.maxlist = 2
print(reprlib.repr([1, 2, 3]), reprlib.Repr().repr([1, 2, 3]))
