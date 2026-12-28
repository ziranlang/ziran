# Covers: stdlib._bz2 stdlib.bz2
import _bz2
import bz2

print(_bz2.BZ2Compressor is bz2.BZ2Compressor, _bz2.BZ2Decompressor is bz2.BZ2Decompressor)
compressor = _bz2.BZ2Compressor(3)
parts = [b'a', b'aa', b'aaaa', bytearray(b'bc'), memoryview(b'\x00end')]
data = b''.join(parts)
result = b''
for part in parts:
    result += compressor.compress(part)
    print(len(result))
result += compressor.flush()
print(result[:4], bz2.decompress(result) == data)
for method in (compressor.flush, lambda: compressor.compress(b'new')):
    try:
        method()
    except ValueError as exc:
        print(type(exc).__name__, str(exc))

reader = _bz2.BZ2Decompressor()
print(reader.eof, reader.needs_input, reader.unused_data)
print(reader.decompress(b''), reader.needs_input)
for piece in (result[:3], result[3:7], result[7:] + b'tail'):
    print(reader.decompress(piece, 2), reader.needs_input, reader.eof, reader.unused_data)
for cap in (0, 1, 5, 5, 1):
    if reader.eof:
        break
    print(reader.decompress(b'', max_length=cap), reader.needs_input, reader.eof, reader.unused_data)
try:
    reader.decompress(b'new')
except EOFError as exc:
    print(type(exc).__name__, str(exc))
