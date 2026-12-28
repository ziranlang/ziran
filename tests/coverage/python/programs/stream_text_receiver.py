# Covers: stdlib.io.TextIOWrapper stdlib.io.BufferedIOBase
import io


class Reader(io.BufferedIOBase):
    def __init__(self, pieces):
        super().__init__()
        self.pieces = list(pieces)
        self.calls = []

    def readable(self):
        return True

    def read1(self, n=-1):
        self.calls.append(n)
        return self.pieces.pop(0) if self.pieces else b''


reader = Reader([b'h\xc3', b'\xa9\r', b'\nnext\n'])
wrapper = io.TextIOWrapper(reader, encoding='utf-8')
print(wrapper.readlines())
print(reader.calls)
print(wrapper.detach() is reader, reader.closed)
