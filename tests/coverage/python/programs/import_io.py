# Covers: stdlib.io stdlib._io stdlib._pyio
import io
from _io import StringIO
from _pyio import BytesIO

for factory in (io.StringIO, StringIO):
    with factory('a🐍c\nnext') as text:
        print(text.read(2), text.tell(), text.write('!'))
        print(text.seek(0), repr(text.readline()), text.read())
        print(text.truncate(3), text.getvalue(), text.tell())
    print(text.closed)
    try:
        text.read()
    except ValueError:
        print('closed')

for factory in (io.BytesIO, BytesIO):
    data = factory(b'abcd')
    print(data.seek(-2, io.SEEK_END), data.write(b'X'), list(data.getvalue()))
    print(data.seek(6), data.write(b'\xff'), list(data.getvalue()))
    print(data.seek(-99, io.SEEK_CUR), list(data.read(3)), data.truncate())
