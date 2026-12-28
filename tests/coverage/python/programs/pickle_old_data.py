# Covers: stdlib.pickle
import pickle

for protocol in range(6):
    for item in [b'', b'abc', b'\x00\xff\n', bytearray(), bytearray(b'hello'), {1, 2}, frozenset([1]), [b'abc', b'\xf8', b'']]:
        data = pickle.dumps(item, protocol)
        result = pickle.loads(data)
        print(data, type(result).__name__, result == item)
    data = pickle.dumps([b'z', bytearray(b'abc'), {1, 2}, frozenset([1])], protocol, fix_imports=False)
    print(data, pickle.loads(data, fix_imports=False))
