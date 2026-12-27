# Covers: stdlib.io.RawIOBase stdlib.io.BufferedIOBase stdlib.io.IOBase
import io


raw = io.RawIOBase()
source = list(b'abcdef')


def fill(target):
    n = min(len(target), 3, len(source))
    for i in range(n):
        target[i] = source.pop(0)
    return n


raw.readinto = fill
print(raw.read(2), raw.readall(), raw.read())
raw.readinto = lambda target: None
print(raw.read(1), raw.readall())
stream = io.IOBase()
stream.seek = lambda offset, whence: (offset + 10) * whence
print(stream.tell())
output = []
stream.write = output.append
print(stream.writelines(['one', 'two']), output)
data = io.BytesIO(b'one\ntwo\nthree!')
stream.read = data.read
print(stream.readline(2), stream.readline(), stream.readlines())
flushes = []
stream.flush = lambda: flushes.append('flush')
stream.close()
stream.close()
print(flushes, stream.closed)
buffered = io.BufferedIOBase()
source = io.BytesIO(b'01234')
buffered.read = source.read
buffered.read1 = source.read1
target = bytearray(3)
print(buffered.readinto(target), bytes(target))
print(buffered.readinto1(target), bytes(target))
print(buffered.readinto(target), bytes(target))
print(isinstance(source, io.BufferedIOBase), isinstance(source, io.IOBase))
print(isinstance(io.StringIO(), io.TextIOBase), issubclass(io.StringIO, io.IOBase))
