# Covers: stdlib.zlib stdlib.gzip stdlib.binascii stdlib.binascii.crc32 stdlib.binascii.hexlify stdlib.binascii.unhexlify stdlib.gzip.compress stdlib.gzip.decompress stdlib.zlib.adler32 stdlib.zlib.compress stdlib.zlib.crc32 stdlib.zlib.decompress
import zlib
import gzip
import binascii

data = b'hello\x00world\xff'
print(list(binascii.hexlify(data)), list(binascii.unhexlify('61FF00')))
print(binascii.crc32(data), zlib.adler32(data))
print(zlib.crc32(b'world\xff', zlib.crc32(b'hello\x00')), zlib.adler32(b'world\xff', zlib.adler32(b'hello\x00')))
for bits in [15, -15, 31]:
    print(list(zlib.decompress(zlib.compress(data, 6, bits), bits)))
print(list(zlib.decompress(b'x\x9c\xcbH\xcd\xc9\xc9\x07\x00\x06,\x02\x15')))
first = gzip.compress(data, mtime=123)
print(list(first[:10]), list(gzip.decompress(first + gzip.compress(b'end', mtime=0))))
