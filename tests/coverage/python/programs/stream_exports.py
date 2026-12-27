# Covers: stdlib.io.BytesIO
# Calls: stdlib.io.BytesIO.getbuffer
import io

stream = io.BytesIO(b'abc')
view = stream.getbuffer()
view[1] = 90
print(stream.getvalue(), view.readonly, view.tolist())
other = view[1:]
view.release()
for action in (stream.close, lambda: stream.write(b'!'), lambda: stream.truncate(2)):
    try:
        action()
    except BufferError as error:
        print(str(error))
print(stream.closed, stream.tell(), other.tobytes())
other.release()
stream.write(b'hi')
print(stream.getvalue(), stream.close(), stream.closed)

stream = io.BytesIO(b'012345')
left = stream.getbuffer()
right = stream.getbuffer()
part = right[1:4]
print(stream.readinto(part), stream.getvalue(), left.tobytes())
part.release()
left.release()
try:
    stream.close()
except BufferError as error:
    print(str(error))
right.release()
stream.truncate(2)
with stream.getbuffer() as short:
    print(short.tobytes())
print(stream.close())
