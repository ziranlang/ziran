# Covers: stdlib.pickle stdlib._pickle
from pickle import dumps, loads
import _pickle

for value in [(), (1,), (1, 2), (1, 2, 3), (4, 3, 2, 1), [], [1], [1, 2, 3], {}, {'a': 'b'}, {'one': 1, 'two': [0, (True, False)]}, {1, 2, 3}, frozenset([1, 2])]:
    for p in [4, 5]:
        b = dumps(value, protocol=p)
        print(list(b), _pickle.loads(b) == value, type(loads(b)).__name__)
print(list(loads(dumps(bytearray(b'\x00zx\xff'), protocol=5))))
print(list(_pickle.dumps(bytearray(b'zx'), protocol=5)))
