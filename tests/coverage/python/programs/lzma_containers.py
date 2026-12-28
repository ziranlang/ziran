# Covers: stdlib.lzma stdlib._lzma
import lzma
import _lzma

payload = bytes(range(127)) * 5 + b'xyz' * 400
for fmt, filters in ((lzma.FORMAT_XZ, None), (lzma.FORMAT_ALONE, None),
                     (lzma.FORMAT_RAW, [{'id': lzma.FILTER_LZMA1, 'dict_size': 4096, 'lc': 2, 'lp': 2, 'pb': 1}]),
                     (lzma.FORMAT_RAW, [{'id': lzma.FILTER_DELTA, 'dist': 5}, {'id': lzma.FILTER_LZMA2}])):
    c = _lzma.LZMACompressor(format=fmt, filters=filters)
    parts = [c.compress(b''), c.compress(payload[:311]), c.compress(memoryview(payload)[311:])]
    print([len(x) for x in parts])
    data = b''.join(parts) + c.flush()
    print(lzma.decompress(data, format=fmt, filters=filters) == payload)
    dec = lzma.LZMADecompressor(format=fmt, filters=filters)
    first = dec.decompress(data + b'tail', 13)
    print(first == payload[:13], dec.eof, dec.needs_input, dec.check)
    print(dec.decompress(b'') == payload[13:], dec.unused_data, dec.eof)
print(lzma.decompress(lzma.compress(b'first') + lzma.compress(b'second', format=2)))
