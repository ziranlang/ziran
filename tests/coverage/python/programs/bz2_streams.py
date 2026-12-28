# Covers: stdlib.bz2
import bz2

data = bytes(range(256)) * 31 + b'\xff' * 11000
first = bz2.compress(data)
second = bz2.compress(b'last')
print(first[:3], bz2.decompress(first + second) == data + b'last')
reader = bz2.BZ2Decompressor()
out = reader.decompress(first + second, max_length=17)
print(out == data[:17], reader.needs_input, reader.eof)
out += reader.decompress(b'')
print(out == data, reader.eof, reader.unused_data == second)
try:
    reader.decompress(b'')
except EOFError as exc:
    print(type(exc).__name__)
