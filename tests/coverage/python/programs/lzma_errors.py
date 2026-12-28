# Covers: stdlib.lzma stdlib._lzma
import lzma
import _lzma

for values in ({'format': 0}, {'format': 8}, {'format': 3}, {'format': 2, 'check': 1},
               {'check': 2}, {'filters': []}, {'preset': -1}, {'preset': 10},
               {'preset': 6, 'filters': []}):
    try:
        lzma.LZMACompressor(**values)
    except Exception as e:
        print(type(e).__name__, str(e))
for values in ({'format': 8}, {'format': 3}, {'format': 3, 'memlimit': 1},
               {'filters': []}, {'memlimit': -1}):
    try:
        _lzma.LZMADecompressor(**values)
    except Exception as e:
        print(type(e).__name__, str(e))
stream = lzma.compress(b'abc')
for bad in (b'', b'junk', b'\xff', stream[:-1], stream[:-5] + b'\x01' + stream[-4:]):
    try:
        print(lzma.decompress(bad))
    except lzma.LZMAError as e:
        print(type(e).__name__, str(e))
try:
    lzma.decompress(stream, memlimit=1)
except lzma.LZMAError as e:
    print(str(e))
