# Covers: stdlib.io.TextIOWrapper
# Calls: stdlib.io.TextIOWrapper.detach stdlib.io.TextIOWrapper.fileno stdlib.io.TextIOWrapper.flush stdlib.io.TextIOWrapper.isatty stdlib.io.TextIOWrapper.reconfigure stdlib.io.TextIOWrapper.truncate stdlib.io.TextIOWrapper.writelines
import io

raw = io.BytesIO()
stream = io.TextIOWrapper(raw, encoding='utf-8', newline='\r\n')
print(stream.writable(), stream.readable(), stream.seekable(), stream.isatty())
try:
    stream.fileno()
except io.UnsupportedOperation as exc:
    print(type(exc).__name__, str(exc))
print(stream.writelines(['café', '\n', 'tea']), raw.getvalue())
print(stream.flush(), raw.getvalue(), stream.tell())
print(stream.reconfigure(newline='\n', line_buffering=True))
print(stream.write('!'), raw.getvalue())
print(stream.write('\n'), raw.getvalue())
print(stream.seek(0), repr(stream.readline()), repr(stream.read(2)), repr(stream.read()))
print(stream.seek(0), stream.truncate(5), stream.tell())
print(stream.detach() is raw, raw.getvalue(), raw.closed)
for action in (stream.flush, stream.detach, stream.close):
    try:
        action()
    except ValueError as error:
        print(str(error))
raw = io.BytesIO(b'one\rtwo\nthree\r\nfour')
with io.TextIOWrapper(raw, encoding='utf-8') as stream:
    print(repr(stream.read(2)), stream.readlines())
    print(stream.seek(0), repr(stream.read()))
print(raw.closed)
