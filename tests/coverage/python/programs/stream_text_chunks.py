# Covers: stdlib.io.TextIOWrapper stdlib.io.BytesIO
import io

for prefix, separator in ((8191, '𝄞'), (8191, '\r\n'), (8191, 'é'), (8189, '☃')):
    data = ('a' * prefix + separator + 'xyz\r\n').encode()
    wrapper = io.TextIOWrapper(io.BytesIO(data), encoding='utf-8')
    first = wrapper.read(prefix)
    print(len(first), wrapper.tell(), repr(wrapper.read(1)), wrapper.tell())
    print(repr(wrapper.read()), wrapper.newlines, wrapper.tell())
    wrapper.close()
for newline in (None, '', '\n', '\r', '\r\n'):
    wrapper = io.TextIOWrapper(io.BytesIO(b'a\rb\nc\r\nd'), encoding='latin-1', newline=newline)
    print(repr(newline), wrapper.readlines(), wrapper.newlines)
    wrapper.seek(0)
    print(wrapper.read(1), wrapper.tell())
    wrapper.close()
raw = io.BytesIO()
stream = io.TextIOWrapper(raw, encoding='ascii', errors='replace', write_through=True)
print(stream.write('naïve'), raw.getvalue())
stream.reconfigure(encoding='latin-1')
print(stream.write('é'), raw.getvalue())
stream.seek(0)
print(stream.read(1))
try:
    stream.reconfigure(encoding='utf-8')
except io.UnsupportedOperation as error:
    print(type(error).__name__, str(error))
stream.close()
for data in (b'a\rb', b'a\r\nb', b'a\r', b'x' * 8191 + b'\r\ny'):
    stream = io.TextIOWrapper(io.BytesIO(data), encoding='utf-8')
    stream.read(len(data) - 3 if len(data) > 100 else 1)
    before = stream.tell()
    first = stream.read(1)
    after = stream.tell()
    print(before, repr(first), after, stream.seek(before), repr(stream.read(1)))
    print(stream.seek(after), repr(stream.read()))
    stream.close()
