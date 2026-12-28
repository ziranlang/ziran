# Covers: stdlib.lzma
import lzma

data = bytes(range(256)) * 31 + b'\xff' * 11000
first = lzma.compress(data)
second = lzma.compress(b'last')
print(first[:6], lzma.decompress(first + second) == data + b'last')
reader = lzma.LZMADecompressor()
out = reader.decompress(first + second, max_length=17)
print(out == data[:17], reader.needs_input, reader.eof)
out += reader.decompress(b'')
print(out == data, reader.eof, reader.unused_data == second)
try:
    reader.decompress(b'')
except EOFError as exc:
    print(type(exc).__name__)
