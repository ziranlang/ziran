# Covers: stdlib.pickle stdlib._pickle stdlib.pickle.DEFAULT_PROTOCOL stdlib.pickle.HIGHEST_PROTOCOL
import pickle, _pickle

print(pickle.HIGHEST_PROTOCOL, pickle.DEFAULT_PROTOCOL, pickle.Pickler is _pickle.Pickler)
for v in [None, True, False, 0, 255, 256, 65535, 65536, -1, -(2**31), 2**31, -(2**31)-1, 2**125, -(2**160), -25.875, 0.125, '', 'hi 🐍', b'', b'\x00\xffabc']:
    for protocol in [3, 4, 5]:
        b = pickle.dumps(v, protocol=protocol)
        print(list(b), _pickle.loads(b) == v, pickle.loads(_pickle.dumps(v, protocol)) == v)
