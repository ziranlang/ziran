# Covers: stdlib.zlib.compressobj stdlib.zlib.decompressobj stdlib.zlib.error
import zlib

writer = zlib.compressobj()
print(writer.flush().hex())
reader = zlib.decompressobj()
print(reader.decompress(bytes.fromhex('789c030000000001')), reader.eof, reader.flush())
for operation in (writer.copy, writer.flush, lambda: writer.compress(b'a'),
                  reader.copy, lambda: reader.decompress(b'b'), lambda: reader.flush(0),
                  lambda: zlib.decompressobj().decompress(b'bad'),
                  lambda: zlib.decompressobj().decompress(b'', -1),
                  lambda: zlib.decompressobj(7), lambda: zlib.compressobj(-2),
                  lambda: zlib.compressobj(method=4), lambda: zlib.compressobj(wbits=-8),
                  lambda: zlib.compressobj(memLevel=10), lambda: zlib.compressobj(strategy=5),
                  lambda: zlib.compressobj(wbits=31, zdict=b'abc')):
    try:
        print(operation())
    except (ValueError, zlib.error) as exc:
        print(type(exc).__name__, str(exc))

for packet in (b'bad', bytes.fromhex('789c030000000002')):
    reader = zlib.decompressobj()
    for piece in (packet, b'x', b''):
        try:
            print(reader.decompress(piece))
        except zlib.error as exc:
            print(str(exc), reader.unconsumed_tail)
    print(reader.flush(), reader.eof)
