# Covers: stdlib.struct.Struct
# Calls: stdlib.struct.Struct.pack stdlib.struct.Struct.pack_into stdlib.struct.Struct.unpack stdlib.struct.Struct.unpack_from stdlib.struct.Struct.iter_unpack
import struct

for fmt in ('<hi', '>hi', '!hi'):
    pair = struct.Struct(fmt)
    packed = pair.pack(-32768, 1234567)
    print(packed, pair.unpack(packed))
    data = bytearray(b'[' + packed * 2 + b']')
    print(pair.pack_into(data, 1, 32767, -1234567), data)
    print(pair.unpack_from(data, 1), pair.unpack_from(data, -7))
    print(list(pair.iter_unpack(data[1:-1])))
    try:
        pair.unpack(packed[:-1])
    except struct.error as error:
        print(str(error))
