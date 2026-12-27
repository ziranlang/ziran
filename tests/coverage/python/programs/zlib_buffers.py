# Covers: stdlib.zlib.compressobj stdlib.zlib.decompressobj
import zlib

# CPython zlib.compress(b'alpha beta gamma delta') followed by another record.
packet = bytes.fromhex('789c4bcc29c84854484a2d4954484fcccd4d544849cd294904005c720810') + b'tail'
reader = zlib.decompressobj(wbits=0)
print(reader.decompress(memoryview(packet), max_length=3), reader.eof, reader.unconsumed_tail.hex())
other = reader.copy()
print(reader.flush(1), reader.unused_data, reader.unconsumed_tail, reader.eof)
print(other.decompress(other.unconsumed_tail), other.eof, other.unused_data, other.unconsumed_tail)
print(other.decompress(b'more'), other.unused_data, other.flush())
for bits in (-15, 15, 31):
    writer = zlib.compressobj(wbits=bits)
    head = writer.compress(bytearray(b'first\x00'))
    branch = writer.copy()
    for stream, text in ((writer, b'first'), (branch, b'second')):
        wire = head + stream.compress(text) + stream.flush()
        reader = zlib.decompressobj(47 if bits > 0 else bits)
        print(bits, reader.decompress(wire[:3]), reader.eof, reader.decompress(wire[3:]), reader.eof)

# CPython compressobj(zdict=b'pattern ') with a match in the dictionary.
packet = bytes.fromhex('78bb0f11031f2b80d39539f989290030c00609')
for dictionary in (b'pattern ', b'other'):
    reader = zlib.decompressobj(zdict=dictionary)
    try:
        print(reader.decompress(packet), reader.eof)
    except zlib.error as exc:
        print(str(exc))
for bits in (-15, 15):
    writer = zlib.compressobj(wbits=bits, zdict=b'pattern ')
    packed = writer.compress(b'pattern payload') + writer.flush()
    reader = zlib.decompressobj(bits, b'pattern ')
    print(reader.decompress(packed), reader.eof)
