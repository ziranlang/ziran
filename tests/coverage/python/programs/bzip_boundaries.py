# Covers: stdlib._bz2 stdlib.bz2
import _bz2
import bz2

for raw in (b'', b'abc', b'aaaa' * 300):
    stream = bz2.compress(raw)
    for limit in (0, len(raw), len(raw)+1, -1):
        dec = _bz2.BZ2Decompressor()
        first = dec.decompress(stream + b'end', limit)
        print(len(first), dec.eof, dec.needs_input, dec.unused_data)
        if not dec.eof:
            print(first + dec.decompress(b'') == raw, dec.eof, dec.needs_input, dec.unused_data)
    dec = _bz2.BZ2Decompressor()
    head = dec.decompress(stream[:-6])
    print(len(head), dec.eof, dec.needs_input)
    tail = dec.decompress(stream[-6:])
    print(head + tail == raw, dec.eof, dec.needs_input)

for bad in (b'bad', b'BZh0', b'BZh9X'):
    dec = bz2.BZ2Decompressor()
    try:
        dec.decompress(bad)
    except OSError as exc:
        print(str(exc))
try:
    _bz2.BZ2Compressor(0)
except ValueError as exc:
    print(str(exc))
