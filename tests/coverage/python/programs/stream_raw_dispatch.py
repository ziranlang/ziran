# Covers: stdlib.io.RawIOBase
import io


class Reader(io.RawIOBase):
    def __init__(self, data):
        super().__init__()
        self.data = data
        self.events = []

    def readinto(self, b):
        size = min(len(self.data), len(b), 3)
        b[:size] = self.data[:size]
        self.data = self.data[size:]
        return size

    def readable(self):
        return True

    def close(self):
        self.events.append('close')
        super().close()

    def flush(self):
        self.events.append('flush')

    def seek(self, offset, whence):
        return 40 + offset + whence


raw = Reader(b'abc\ndef\nlast')
with raw as stream:
    print(stream is raw, stream.tell(), stream.read(2), stream.readline(), stream.readlines())
print(raw.closed, raw.events)
raw = Reader(b'first\nsecond')
with io.BufferedReader(raw, 4) as reader:
    print(reader.readline(), reader.read())
print(raw.closed, raw.events)
