# Covers: stdlib.gzip.BadGzipFile stdlib.zlib.error stdlib.gzip.decompress stdlib.zlib.compress stdlib.zlib.decompress stdlib.gzip.compress
# Calls: stdlib.gzip.BadGzipFile.add_note stdlib.gzip.BadGzipFile.with_traceback stdlib.zlib.error.add_note stdlib.zlib.error.with_traceback
import gzip
import zlib

for error in (gzip.BadGzipFile('bad stream'), zlib.error('invalid')):
    try:
        raise error
    except (gzip.BadGzipFile, zlib.error) as caught:
        print(type(caught).__name__, isinstance(caught, OSError), caught is error)
        print(caught.add_note('while reading'), caught.__notes__)
        print(caught.with_traceback(None) is caught, caught.__traceback__)
for data in (b'', b'A', b'\x1f', b'\n\r', b'\'"', b'file', b'\x1f\x8b', b'\x1f\x8b' + bytes(8)):
    try:
        print(gzip.decompress(data))
    except gzip.BadGzipFile as error:
        print(type(error) is gzip.BadGzipFile, isinstance(error, OSError), str(error))
    except EOFError as error:
        print(str(error))
    try:
        print(zlib.decompress(data))
    except zlib.error as error:
        print(type(error) is zlib.error, str(error))
for compress in (zlib.compress, gzip.compress):
    for level in (-2, 10):
        try:
            compress(b'abc', level)
        except zlib.error as error:
            print(type(error) is zlib.error, str(error))
