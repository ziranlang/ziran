# Covers: stdlib.bz2 stdlib._bz2
import bz2
import _bz2

print(bz2.__all__)
print(_bz2.BZ2Compressor is bz2.BZ2Compressor)
print(_bz2.BZ2Decompressor is bz2.BZ2Decompressor)
print(_bz2.BZ2Compressor.__module__, _bz2.BZ2Decompressor.__module__, bz2.BZ2File.__module__)
print(hasattr(_bz2, 'BZ2File'), hasattr(_bz2, 'open'), hasattr(_bz2, 'compress'))
class Level:
    def __index__(self):
        return 7

writer = bz2.BZ2Compressor(Level())
stream = writer.compress(b'abc') + writer.flush()
print(stream[:4])
reader = bz2.BZ2Decompressor()
print(reader.decompress(data=stream, max_length=Level()))
for fn in (lambda: bz2.BZ2Compressor(compresslevel=1),
           lambda: bz2.BZ2Compressor().compress(data=b'hello'),
           lambda: bz2.BZ2Decompressor().decompress(stream, 2**100)):
    try:
        fn()
    except Exception as exc:
        print(type(exc).__name__)
