# Covers: stdlib.io.BytesIO stdlib.io.StringIO
import io

for stream in (io.BytesIO(b'abc'), io.StringIO('abc')):
    for method in (stream.writelines, stream.fileno, stream.detach):
        try:
            method(32, 17)
        except Exception as exc:
            print(type(exc).__name__, str(exc))
    try:
        stream.writelines((b'a' if isinstance(stream, io.BytesIO) else 'a', None))
    except TypeError as exc:
        print(str(exc), stream.tell())
stream = io.BytesIO(b'abcd')
for method in (stream.readinto, stream.readinto1):
    for args in ((), (None,), (1, 2)):
        try:
            method(*args)
        except TypeError as exc:
            print(str(exc))
for method in (stream.read1, stream.getbuffer):
    try:
        method(1, 2)
    except TypeError as exc:
        print(str(exc))
view = stream.getbuffer()
print(type(view).__name__, isinstance(view, memoryview))
view.release()
