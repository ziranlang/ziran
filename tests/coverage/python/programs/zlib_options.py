# Covers: stdlib.zlib.DEF_MEM_LEVEL stdlib.zlib.compressobj stdlib.zlib.decompressobj
import zlib

print(zlib.DEF_MEM_LEVEL)
for memory in (0, 1, zlib.DEF_MEM_LEVEL, 9, 10):
    try:
        writer = zlib.compressobj(memLevel=memory)
        packet = writer.compress(b'hello world!') + writer.flush()
        reader = zlib.decompressobj(wbits=0)
        print(memory, packet.hex(), reader.decompress(packet), reader.eof)
    except ValueError as exc:
        print(memory, str(exc))
for bits in (-16, -15, -9, -8, 0, 8, 9, 15, 16, 23, 24, 25, 31, 32, 40, 47, 48):
    for make in (zlib.compressobj, zlib.decompressobj):
        try:
            make(wbits=bits)
            print(bits, 'ok')
        except ValueError as exc:
            print(bits, str(exc))
