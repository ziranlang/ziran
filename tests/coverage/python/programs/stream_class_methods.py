# Covers: stdlib.io
import io


def override(*args):
    return 'override'


for cls, initial, extra in ((io.BytesIO, b'abc\ndef', b'+'), (io.StringIO, 'abc\ndef', '+')):
    stream = cls(initial)
    read = cls.read
    for name in ('read', 'readline', 'seek', 'tell', 'write', 'getvalue', 'close', 'truncate'):
        setattr(stream, name, override)
    print(stream.read(1), read(stream, 1), cls.readline(stream), cls.tell(stream))
    print(cls.seek(stream, 2), cls.write(stream, extra), cls.getvalue(stream))
    print(cls.truncate(stream, 3), cls.getvalue(stream))
    print(cls.writelines(stream, [extra]), cls.getvalue(stream))
    print(cls.__exit__(stream, None, None, None), stream.closed)
    print(cls.close(stream), stream.closed)
    try:
        read(1)
    except TypeError as error:
        print(str(error))


class Reader(io.BytesIO):
    def read(self, size=-1):
        return b'custom'

    def readinto(self, buf):
        return 0


reader = Reader(b'abc')
buf = bytearray(2)
print(reader.read(1), io.BytesIO.read(reader, 1), reader.tell())
print(reader.readinto(buf), io.BytesIO.readinto(reader, buf), buf, reader.tell())
