# Covers: stdlib.lzma
import lzma

for fmt, codec, delta in ((lzma.FORMAT_XZ, lzma.FILTER_LZMA2, False),
                         (lzma.FORMAT_XZ, lzma.FILTER_LZMA2, True),
                         (lzma.FORMAT_ALONE, lzma.FILTER_LZMA1, False)):
    chain = [{'id': lzma.FILTER_DELTA, 'dist': 2}] if delta else []
    chain.append({'id': codec, 'dict_size': 262144})
    stream = lzma.compress(b'abc' * 8, format=fmt, filters=chain)
    for limit in (262144, 328159, 328160, 328343, 328344, 328695, 328696, 1048576):
        try:
            print(limit, lzma.decompress(stream, memlimit=limit))
        except lzma.LZMAError as exc:
            print(limit, str(exc))
