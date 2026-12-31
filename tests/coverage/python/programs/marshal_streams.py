# Covers: stdlib.marshal
import io
import marshal
import os


class Stream:
    def __init__(self, data):
        self.file = io.BytesIO(data)

    def read(self, size):
        print('probe', size)
        return b''

    def readinto(self, view):
        print(type(view).__name__, view.format, view.readonly, len(view))
        return self.file.readinto(view)


for data in (b'i\1\0\0\0', b'i\1', b'', b's\0\0\0\0', b'z\0'):
    try:
        print(marshal.load(Stream(data)))
    except EOFError as error:
        print(str(error))


class Invalid(Stream):
    def readinto(self, view):
        return self.count


for count in (None, -1, 2, 0, 1.2, 2**70):
    stream = Invalid(b'')
    stream.count = count
    try:
        marshal.load(stream)
    except (EOFError, ValueError, TypeError) as error:
        print(type(error).__name__, str(error))


# Instance overrides on a concrete BytesIO must also see scalar requests.
file = io.BytesIO(marshal.dumps(list(range(20)), 2) + b'end')
readinto = file.readinto
sizes = []


def record(view):
    sizes.append(len(view))
    return readinto(view)


file.readinto = record
print(marshal.load(file), sizes, file.read())

# Only flagged words reserve a slot. A reference within the list and a
# second complete record beyond its declared length must stay distinct.
words = (b'i\x00\x00\x00\x80' + b'\xe9\xff\xff\xff\x7f') * 9
packet = b'[\x13\0\0\0' + words + b'r\x08\0\0\0'
tail = b'i\x2a\0\0\0'
for source in (packet + tail, memoryview(b'-' + packet + tail)[1:]):
    print(marshal.loads(source))
file = io.BytesIO(packet + tail)
print(marshal.load(file), file.tell(), marshal.load(file))
for cut in (1, 4, 6, 9):
    file = io.BytesIO(packet[:-cut])
    try:
        marshal.load(file)
    except EOFError as error:
        print(str(error), file.tell())

# The raw file and its descriptor must share one offset across reads.
path = 'marshal-raw.bin'
with open(path, 'wb+', buffering=0) as file:
    file.write(b'prefix')
    marshal.dump([1, 2, 'text'], file)
    file.write(b'tail')
    file.seek(0)
    print(os.read(file.fileno(), 2), file.tell())
    buf = bytearray(6)
    print(file.readinto(memoryview(buf)[1:5]), buf, file.tell())
    print(marshal.load(file), file.readall(), file.readinto(buf))
os.unlink(path)
