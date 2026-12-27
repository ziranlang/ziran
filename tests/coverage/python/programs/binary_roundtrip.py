# Covers: stdlib.binascii.a2b_hex stdlib.binascii.b2a_hex stdlib.zlib.DEFLATED stdlib.zlib.MAX_WBITS stdlib.zlib.Z_DEFAULT_COMPRESSION
import binascii
import zlib

for data in (b'', b'abc\x00\xfe\xff', bytes(range(256)) * 2):
    encoded = binascii.b2a_hex(data)
    print(encoded[:16], len(encoded), binascii.a2b_hex(encoded.upper()) == data)
    for bits in (zlib.MAX_WBITS, -zlib.MAX_WBITS):
        stream = zlib.compress(data, zlib.Z_DEFAULT_COMPRESSION, bits)
        if bits > 0:
            print(stream[0] & 15 == zlib.DEFLATED)
        print(zlib.decompress(stream, bits) == data)
