# Covers: stdlib.typing.IO stdlib.typing.BinaryIO stdlib.typing.TextIO
# Reads: stdlib.typing.IO.closed stdlib.typing.IO.mode stdlib.typing.IO.name stdlib.typing.BinaryIO.closed stdlib.typing.BinaryIO.mode stdlib.typing.BinaryIO.name stdlib.typing.TextIO.closed stdlib.typing.TextIO.mode stdlib.typing.TextIO.name stdlib.typing.TextIO.buffer stdlib.typing.TextIO.encoding stdlib.typing.TextIO.errors stdlib.typing.TextIO.line_buffering stdlib.typing.TextIO.newlines
from typing import IO, BinaryIO, TextIO, get_type_hints

for stream in (IO(), BinaryIO(), TextIO()):
    print(stream.closed, stream.mode, stream.name)
    try:
        stream.mode = 'r'
    except AttributeError:
        print('read-only')
    try:
        stream.extra = 1
    except AttributeError:
        print('slotted')

text = TextIO()
print(text.buffer, text.encoding, text.errors, text.line_buffering, text.newlines)
print(TextIO.mode is IO.mode, TextIO.encoding.__isabstractmethod__, IO.closed.fget.__isabstractmethod__)
print(get_type_hints(TextIO.encoding.fget), get_type_hints(TextIO.buffer.fget)['return'] is BinaryIO)


class Named(IO[str]):
    @property
    def name(self):
        return self.label


named = Named()
named.label = 'sample'
print(named.name, isinstance(named, IO), named.mode)
