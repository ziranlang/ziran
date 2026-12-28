# Covers: stdlib.typing.IO stdlib.typing.BinaryIO stdlib.typing.TextIO
# Calls: stdlib.typing.IO.close stdlib.typing.IO.fileno stdlib.typing.IO.flush stdlib.typing.IO.isatty stdlib.typing.IO.read stdlib.typing.IO.readable stdlib.typing.IO.readline stdlib.typing.IO.readlines stdlib.typing.IO.seek stdlib.typing.IO.seekable stdlib.typing.IO.tell stdlib.typing.IO.truncate stdlib.typing.IO.writable stdlib.typing.IO.write stdlib.typing.IO.writelines stdlib.typing.BinaryIO.close stdlib.typing.BinaryIO.fileno stdlib.typing.BinaryIO.flush stdlib.typing.BinaryIO.isatty stdlib.typing.BinaryIO.read stdlib.typing.BinaryIO.readable stdlib.typing.BinaryIO.readline stdlib.typing.BinaryIO.readlines stdlib.typing.BinaryIO.seek stdlib.typing.BinaryIO.seekable stdlib.typing.BinaryIO.tell stdlib.typing.BinaryIO.truncate stdlib.typing.BinaryIO.writable stdlib.typing.BinaryIO.write stdlib.typing.BinaryIO.writelines stdlib.typing.TextIO.close stdlib.typing.TextIO.fileno stdlib.typing.TextIO.flush stdlib.typing.TextIO.isatty stdlib.typing.TextIO.read stdlib.typing.TextIO.readable stdlib.typing.TextIO.readline stdlib.typing.TextIO.readlines stdlib.typing.TextIO.seek stdlib.typing.TextIO.seekable stdlib.typing.TextIO.tell stdlib.typing.TextIO.truncate stdlib.typing.TextIO.writable stdlib.typing.TextIO.write stdlib.typing.TextIO.writelines
from typing import IO, BinaryIO, TextIO, AnyStr, Generic, get_args, get_origin, get_type_hints
from io import BytesIO

# These typing classes define the interface. CPython lets their abstract
# methods run, including argument binding, without opening a file.
for stream, data in ((IO(), 'data'), (BinaryIO(), b'data'), (TextIO(), 'line')):
    print(type(stream).__name__, isinstance(stream, Generic), isinstance(stream, IO))
    print(stream.read(), stream.read(n=1), stream.readline(limit=2), stream.readlines(hint=3))
    print(stream.seek(4, whence=1), stream.tell(), stream.truncate(), stream.truncate(size=1))
    print(stream.fileno(), stream.isatty(), stream.seekable(), stream.readable(), stream.writable())
    print(stream.write(s=data), stream.writelines(lines=[data]), stream.flush(), stream.close())
    with stream as entered:
        print(entered is None)
    for method, args in ((stream.seek, ()), (stream.close, (1,)), (stream.write, ())):
        try:
            method(*args)
        except TypeError:
            print('bad arguments')

print(IO.__parameters__ == (AnyStr,), IO[bytes] is IO[bytes], type(IO[str]()) is IO)
for cls in (BinaryIO, TextIO):
    base = cls.__orig_bases__[0]
    print(get_origin(base) is IO, get_args(base), cls.__parameters__)
    try:
        cls[int]
    except TypeError:
        print('already specialized')
print(IO.read.__isabstractmethod__, BinaryIO.write is IO.write, TextIO.write is IO.write)
print(get_type_hints(IO.read), get_type_hints(BinaryIO.write))


class Memory(BinaryIO):
    def __init__(self):
        self.storage = BytesIO()

    def write(self, s):
        return self.storage.write(s)

    def __enter__(self):
        return self

    def __exit__(self, kind, error, trace):
        self.storage.close()


with Memory() as sink:
    print(sink.write(b'typed'), sink.storage.getvalue(), super(Memory, sink).write(b'ignored'))
print(sink.storage.closed)
