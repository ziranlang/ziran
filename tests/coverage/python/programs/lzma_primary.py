# Covers: stdlib.lzma stdlib._lzma
import lzma
import _lzma

print(_lzma.LZMACompressor is lzma.LZMACompressor, _lzma.LZMADecompressor is lzma.LZMADecompressor)
print([n for n in range(16) if lzma.is_check_supported(n)])
print(lzma.compress(b'').hex())
for check in (lzma.CHECK_NONE, lzma.CHECK_CRC32, lzma.CHECK_CRC64, lzma.CHECK_SHA256):
    raw = bytes(range(36)) * 3 + b'a' * 401
    data = lzma.compress(raw, check=check, preset=0)
    dec = _lzma.LZMADecompressor()
    print(dec.check, dec.decompress(data[:12]), dec.check, dec.needs_input)
    print(dec.decompress(data[12:] + b'abc') == raw, dec.eof, dec.needs_input, dec.unused_data)
for preset in range(10):
    data = lzma.compress(b'hello\xff' * 20, preset=preset)
    print(data[:6], data[16], lzma.decompress(memoryview(data)) == b'hello\xff' * 20)
