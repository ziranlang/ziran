# Covers: stdlib.zlib.compressobj stdlib.zlib.decompressobj stdlib.zlib.Z_NO_FLUSH stdlib.zlib.Z_PARTIAL_FLUSH stdlib.zlib.Z_SYNC_FLUSH stdlib.zlib.Z_FULL_FLUSH stdlib.zlib.Z_BLOCK stdlib.zlib.Z_FINISH stdlib.zlib.Z_TREES
import zlib

for mode in (zlib.Z_NO_FLUSH, zlib.Z_PARTIAL_FLUSH, zlib.Z_SYNC_FLUSH,
             zlib.Z_FULL_FLUSH, zlib.Z_BLOCK, zlib.Z_TREES):
    encoder = zlib.compressobj()
    start = encoder.compress(b'frame one')
    try:
        part = encoder.flush(mode)
    except zlib.error as exc:
        print(mode, str(exc))
        continue
    end = encoder.compress(b'next') + encoder.flush(zlib.Z_FINISH)
    reader = zlib.decompressobj()
    print(mode, start.hex(), part.hex(), end.hex())
    print(reader.decompress(start + part), reader.eof, reader.decompress(end), reader.eof)
