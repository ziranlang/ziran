# Covers: stdlib.zlib.DEF_BUF_SIZE stdlib.zlib.Z_BEST_COMPRESSION stdlib.zlib.Z_BEST_SPEED stdlib.zlib.Z_NO_COMPRESSION stdlib.zlib.compress stdlib.zlib.decompress
import zlib

print(zlib.DEF_BUF_SIZE)
for level in (zlib.Z_NO_COMPRESSION, zlib.Z_BEST_SPEED, zlib.Z_BEST_COMPRESSION):
    data = b'ziran\0' * 40
    stream = zlib.compress(data, level=level)
    print(level, len(stream) < len(data), zlib.decompress(stream, bufsize=zlib.DEF_BUF_SIZE) == data)
