# Covers: stdlib.bz2
import bz2


for level in (0, -1, 10, None, 1.5, '4'):
    try:
        bz2.compress(b'data', level)
    except (TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
stream = bz2.compress(b'letters')
for data in (b'x', b'B', b'BZ', b'BZh', b'BZh0', b'BZh9Q', b'invalid',
             stream[:9], stream[:-1], stream + b'BZh1', stream + b'BZh1x',
             stream[:10] + b'\x00\x00\x00\x00' + stream[14:]):
    try:
        print(bz2.decompress(data))
    except (OSError, ValueError) as error:
        print(type(error).__name__, str(error))
for data in ('letters', [0, 1], 123):
    for call in (bz2.compress, bz2.decompress):
        try:
            call(data)
        except TypeError as error:
            print(type(error).__name__, str(error))
