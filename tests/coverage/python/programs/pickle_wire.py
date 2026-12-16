# Covers: stdlib.pickle stdlib._pickle stdlib.pickletools
import pickle, _pickle, pickletools
from io import BytesIO

for data in [b'\x80\x03]q\x00(K\x01K\x02h\x00e.', b'\x80\x04\x95\x06\x00\x00\x00\x00\x00\x00\x00\x8c\x02hi\x94.', b'\x80\x05\x96\x03\x00\x00\x00\x00\x00\x00\x00abc\x94.']:
    source = BytesIO(data + b'K\x07.')
    v = _pickle.load(source)
    print(type(v).__name__, len(v), source.tell(), pickle.load(source))
    print(pickle.dumps(v, protocol=data[1]) == data, [op.name for op, arg, pos in pickletools.genops(data)])
    if isinstance(v, list):
        print(v[:2], v[2] is v)
for data in [b'\x80\x04\x95\x09\x00\x00\x00\x00\x00\x00\x00N.', b'\x80\x04\x95\x03\x00\x00\x00\x00\x00\x00\x00N.XK\x07.']:
    f = BytesIO(data)
    try:
        print(pickle.load(f), f.tell())
    except pickle.UnpicklingError as e:
        print(str(e), f.tell())
try:
    pickle.loads(BytesIO(b'N.'))
except TypeError as e:
    print(str(e))
