# Covers: stdlib.io.BytesIO stdlib.io.StringIO
import io

stream = io.BytesIO(b'123')
for obj in (b'abc', 'abc', memoryview(b'ab'), memoryview(bytearray(3))[::2], None):
    try:
        print(stream.readinto(obj))
    except (TypeError, BufferError) as error:
        print(type(error).__name__, str(error))
obj = memoryview(bytearray(3))
obj.release()
try:
    print(stream.readinto(obj))
except (TypeError, ValueError) as error:
    print(type(error).__name__, str(error))
print(stream.tell())
for stream in (io.BytesIO(), io.StringIO()):
    stream.close()
    for method in (stream.tell, stream.read, stream.fileno, stream.detach):
        try:
            method()
        except (ValueError, OSError) as error:
            print(type(error).__name__, str(error))
