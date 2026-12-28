# Covers: stdlib.bz2 stdlib._bz2
import bz2
import _bz2

part = bytes(range(251)) * 20
writer = _bz2.BZ2Compressor(1)
pieces = []
for i in range(22):
    pieces.append(writer.compress(part))
print(any(pieces))
pieces.append(writer.flush())
data = b''.join(pieces)
print(bz2.decompress(data) == part * 22)
decoder = bz2.BZ2Decompressor()
result = []
for pos in range(0, len(data), 111):
    result.append(decoder.decompress(data[pos:pos+111], 1024))
    while not decoder.needs_input and not decoder.eof:
        result.append(decoder.decompress(b'', 4096))
print(decoder.eof, decoder.needs_input, decoder.unused_data, b''.join(result) == part * 22)
