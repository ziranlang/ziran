# Covers: stdlib.bz2 stdlib._bz2
import bz2
import _bz2

raw = b'AAabcd' * 7
stream = bz2.compress(raw)
joined = stream * 4
for fmt in ('B', 'H', 'I'):
    view = memoryview(joined).cast(fmt)
    print(fmt, bz2.decompress(view) == raw * 4)
    comp = _bz2.BZ2Compressor()
    print(bz2.decompress(comp.compress(view) + comp.flush()) == joined)
    dec = _bz2.BZ2Decompressor()
    print(dec.decompress(view) == raw, dec.unused_data == stream * 3)
view = memoryview(joined)[::2]
for call in (bz2.compress, bz2.decompress, _bz2.BZ2Compressor().compress,
             _bz2.BZ2Decompressor().decompress):
    try:
        call(view)
    except Exception as exc:
        print(type(exc).__name__, str(exc))
for level in (2**50, -(2**50)):
    try:
        bz2.compress(raw, level)
    except Exception as exc:
        print(type(exc).__name__, str(exc))
