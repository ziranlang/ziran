import zlib

for i in range(16):
    print(zlib.crc32(b'123456789', i))
