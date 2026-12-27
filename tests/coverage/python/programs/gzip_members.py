# Covers: stdlib.gzip.GzipFile stdlib.gzip.compress stdlib.gzip.decompress stdlib.gzip.BadGzipFile stdlib.io.BytesIO
import gzip
import io

first = gzip.compress(b'abcd', mtime=12)
second = gzip.compress(b'efg', mtime=42)
blob = first + bytes(3) + second
print(gzip.decompress(blob))
with gzip.GzipFile(fileobj=io.BytesIO(blob)) as stream:
    print(stream.mtime, stream.peek(1), stream.mtime, stream.read1(), stream.mtime)
    print(stream.read(1), stream.mtime, stream.read(), stream.mtime)
    print(stream.rewind(), stream.mtime, stream.read(1), stream.mtime)
    print(stream.seek(6), stream.mtime, stream.peek(1))
for offset in (-8, -4):
    broken = bytearray(first)
    broken[offset] ^= 1
    try:
        gzip.decompress(broken)
    except gzip.BadGzipFile as error:
        print(type(error).__name__, str(error))
    try:
        with gzip.GzipFile(fileobj=io.BytesIO(broken)) as stream:
            print(stream.read())
    except gzip.BadGzipFile as error:
        print(type(error).__name__, str(error))
