# Covers: stdlib.io.RawIOBase stdlib.io.TextIOWrapper stdlib.io.BufferedWriter
import io


class Sink(io.RawIOBase):
    def __init__(self, descriptor):
        super().__init__()
        self.descriptor = descriptor
        self.output = bytearray()

    def fileno(self):
        return self.descriptor

    def isatty(self):
        return self.descriptor == 3

    def writable(self):
        return not self.closed

    def seekable(self):
        return True

    def tell(self):
        return len(self.output)

    def write(self, data):
        self.output.extend(data)
        return len(data)

    def truncate(self, size=None):
        if size is None:
            size = len(self.output)
        del self.output[size:]
        return size


for number in (3, 7):
    raw = Sink(number)
    wrapper = io.BufferedWriter(raw) if number == 3 else io.TextIOWrapper(raw, encoding='utf-8')
    print(wrapper.fileno(), wrapper.isatty(), wrapper.writable(), wrapper.seekable())
    print(wrapper.write(b'hello' if number == 3 else 'café'), bytes(raw.output))
    print(wrapper.truncate(3), bytes(raw.output), wrapper.truncate())
    print(wrapper.close(), raw.closed)
