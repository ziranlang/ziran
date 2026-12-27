# Covers: stdlib.codecs.StreamReader.charbuffertype
import codecs
import io
from codecs import StreamReader

print(StreamReader is codecs.StreamReader, codecs.StreamReader.charbuffertype is str)
print(repr(codecs.StreamReader.charbuffertype()), codecs.StreamReader.charbuffertype(42))
for factory in (StreamReader, codecs.getreader('utf-8'), codecs.getreader('ascii'), codecs.getreader('latin-1')):
    reader = factory(io.BytesIO(b'abc\r\ndef'))
    if factory is StreamReader:
        reader.decode = codecs.ascii_decode
    print(factory.charbuffertype is str, reader.charbuffertype is str)
    print(reader.read(chars=1), repr(reader.charbuffer))
    reader.reset()
    print(repr(reader.charbuffer), reader.charbuffer == reader.charbuffertype())
    reader.seek(0)
    print(reader.readlines(keepends=False))

original = StreamReader.charbuffertype
StreamReader.charbuffertype = bytes
raw = StreamReader(io.BytesIO(b'abc'))
print(raw.charbuffertype is bytes, raw.charbuffer, raw.read(0))
raw.reset()
print(raw.charbuffer)
StreamReader.charbuffertype = original
print(raw.charbuffertype is str, raw.charbuffer, StreamReader(io.BytesIO()).charbuffer == '')

def binary(data, errors):
    return (data, len(data))

StreamReader.charbuffertype = bytes
raw = StreamReader(io.BytesIO(b'a\x80\n\xff\x0b\r\nxy\rz'))
raw.decode = binary
print(raw.read(1), raw.readline(), raw.readline(keepends=False), raw.read())
print(raw.seek(0), raw.readlines(keepends=False))
print(raw.seek(0), raw.read(chars=2), raw.charbuffer)
print(raw.seek(0), list(raw))
StreamReader.charbuffertype = original
