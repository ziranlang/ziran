# Covers: stdlib.struct.unpack_from stdlib.struct.Struct
# Calls: stdlib.struct.Struct.unpack_from
import struct


raw = bytes(range(256)) * 16
layout = struct.Struct('<i')
for data in (raw, bytearray(raw), memoryview(raw)[8:-8].cast('I'),
             memoryview(raw)[4:-4].cast('B', (8, 511))):
    for offset in (0, 1, 129, -4, -10, -1, 4094, -4097):
        try:
            print(layout.unpack_from(data, offset), struct.unpack_from('>I', data, offset))
        except struct.error as error:
            print(str(error))
for data in (memoryview(raw)[::2], memoryview(raw), [], 'abc'):
    if isinstance(data, memoryview) and data.c_contiguous:
        data.release()
    try:
        print(layout.unpack_from(data))
    except Exception as error:
        print(type(error).__name__, str(error))

# The high byte supplies the sign even when padding separates the words.
words = b'\x80\0\0\0!\xff\xff\xff\xff!\0\0\0\x80!\x01\x23\x45\x67'
for order in '<>!=':
    for code in 'iIlL':
        fmt = order + code + ('x' + code) * 3
        print(fmt, struct.unpack_from(fmt, b'!' + words, 1))
