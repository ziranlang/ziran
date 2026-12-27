# Covers: stdlib._compression
import _compression
import io
import zlib


class Decoder:
    def __init__(self, *, wbits):
        self.stream = zlib.decompressobj(wbits)
        self.eof = False
        self.needs_input = True
        self.unused_data = b''

    def decompress(self, block, size):
        data = self.stream.decompress(self.stream.unconsumed_tail + block, min(size, 8192))
        self.needs_input = not self.stream.unconsumed_tail
        self.eof = self.stream.eof
        self.unused_data = self.stream.unused_data
        return data


first = zlib.compress(b'one' * 25)
second = zlib.compress(b'TWO' * 2)
source = io.BytesIO(first + second + b'extra bytes')
reader = _compression.DecompressReader(source, Decoder, trailing_error=zlib.error, wbits=15)
print(reader.readable(), reader.seekable(), reader.tell(), reader.read(0))
print(reader.read(5), reader.tell(), reader.seek(70), reader.read(10))
buffer = bytearray(b'.......')
print(reader.readinto(buffer), buffer, reader.tell(), reader.read())
print(reader.seek(-8, io.SEEK_END), reader.readall())
print(reader.seek(-2, io.SEEK_CUR), reader.read(4))
print(reader.seek(1000), reader.read(1), reader.seek(-1), reader.read())
try:
    reader.seek(0, 10)
except ValueError as error:
    print(str(error))
print(reader.close(), reader.closed, source.closed)
for data in (b'', first[:-2], first + second[:-3], b'bad'):
    try:
        with _compression.DecompressReader(io.BytesIO(data), Decoder, wbits=15) as stream:
            print(stream.readall())
    except (EOFError, zlib.error) as error:
        print(type(error).__name__, str(error))
stream = _compression.BaseStream()
for check in (stream._check_can_read, stream._check_can_write, stream._check_can_seek):
    try:
        check()
    except io.UnsupportedOperation as error:
        print(str(error))
stream.close()
try:
    stream._check_not_closed()
except ValueError as error:
    print(str(error))


class Blocks:
    def __init__(self, data, limit):
        self.fp = io.BytesIO(data)
        self.limit = limit
    def read(self, n):
        return self.fp.read(min(n, self.limit))
    def seekable(self):
        return self.fp.seekable()
    def seek(self, n):
        return self.fp.seek(n)

for limit in (1, 3, 13, 128):
    source = Blocks(first + zlib.compress(b'') + second, limit)
    f = _compression.DecompressReader(source, Decoder, wbits=15)
    with f as active:
        print(active is f, f.seek(-5, 2), f.tell(), f.read())
        print(f.seek(-40, 1), f.read(3), f.seek(2), f.read(2), f.seek(0))
        data = bytearray(b'X'*10)
        print(f.readinto(memoryview(data)[1:-1].cast('H')), data, f.tell())
        print(f.read(), f.read(0), f.readall())
    print(f.closed, source.fp.closed, f.close())
    try:
        with f as other:
            print(other is f)
    except ValueError as e:
        print(str(e))
