# Covers: stdlib.lzma stdlib._lzma
import lzma
import _lzma

# An actual CPython XZ stream with a stored LZMA2 chunk and CRC64.
stream = bytes.fromhex('fd377a585a000004e6d6b4460200210116000000742fe5a301000261626300002776271a4a09d82c00011b030b2fb9101fb6f37d010000000004595a')
reader = _lzma.LZMADecompressor()
start = 0
for end in (0, 2, 11, 12, 24, 28, 29, 30, 37, 51, 59, 60):
    print(reader.decompress(stream[start:end]), reader.check, reader.needs_input, reader.eof)
    start = end
try:
    reader.decompress(b'')
except EOFError as exc:
    print(str(exc))
for raw in (b'', b'abc', b'a' * 500):
    for cap in (0, 1, len(raw), -1):
        reader = lzma.LZMADecompressor()
        first = reader.decompress(lzma.compress(raw) + b'tail', cap)
        print(len(first), reader.eof, reader.needs_input, reader.unused_data)
        if not reader.eof:
            print(first + reader.decompress(b'') == raw, reader.eof, reader.unused_data)
writer = _lzma.LZMACompressor()
print(lzma.decompress(writer.flush()))
for action in (writer.flush, lambda: writer.compress(b'hi')):
    try:
        action()
    except ValueError as exc:
        print(str(exc))
