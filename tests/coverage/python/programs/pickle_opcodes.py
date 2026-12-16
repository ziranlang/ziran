# Covers: stdlib.pickletools stdlib.pickle
import pickle, pickletools

for obj in [None, 3.25, -2**40, 'hi 🐍', (1, 2, 3), [True, False, None, [1]], {'n': (1, 2), 'payload': b'hi'}, frozenset([1, 2])]:
    b = pickle.dumps(obj, protocol=5)
    print([(op.name, op.proto, arg, pos) for op, arg, pos in pickletools.genops(b)])
for data in [b'', b'K', b'?', b'N', b'J\x01', b'\x8c\x04a']:
    try:
        print(list(pickletools.genops(data)))
    except ValueError as e:
        print(str(e))
