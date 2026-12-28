# Covers: stdlib.lzma stdlib._lzma
import lzma
import _lzma

raw = bytes(range(256)) * 17
for dist in (1, 4, 17, 256):
    filters = [{'id': lzma.FILTER_DELTA, 'dist': dist},
               {'id': lzma.FILTER_LZMA2, 'dict_size': 65536, 'lc': 2, 'lp': 2, 'pb': 0}]
    data = lzma.compress(raw, filters=filters, check=lzma.CHECK_SHA256)
    reader = _lzma.LZMADecompressor()
    chunks = [reader.decompress(data[:12]), reader.decompress(data[12:], 13)]
    while not reader.needs_input and not reader.eof:
        chunks.append(reader.decompress(b'', 1133))
    print(data[:6], reader.check, reader.eof, reader.unused_data, b''.join(chunks) == raw)
