# Covers: stdlib.io.BufferedIOBase
import io


class Reader(io.BufferedIOBase):
    def __init__(self):
        super().__init__()
        self.calls = []

    def read(self, n=-1):
        self.calls.append(('read', n))
        return b'abc'[:n]

    def read1(self, n=-1):
        self.calls.append(('read1', n))
        return b'xy'[:n]


reader = Reader()
buffer = bytearray(b'.....')
print(reader.readinto(buffer), bytes(buffer))
print(reader.readinto1(memoryview(buffer)[1:4]), bytes(buffer))
print(reader.readinto(bytearray()), reader.calls)
