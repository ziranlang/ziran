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

# Adjacent 15-bit digits may cross a group boundary. Compare the exact
# unshared wire bytes as well as the two readers and the stream position.
for bits in (44, 45, 46, 89, 90, 91):
    for value in ((1 << bits) - 1, -(1 << bits) - 1):
        raw = marshal.dumps(value, 2)
        file = io.BytesIO(raw + tail)
        print(raw.hex(), marshal.loads(raw), marshal.load(file), file.tell(), marshal.load(file))

# Report an invalid earlier digit before a missing final digit.
for digits in (b'\0\x80', b'\1\0\0\x80', b'\1\0\1\0\0', b'\1\0\1\0\0\0'):
    raw = b'l\3\0\0\0' + digits
    for read, source in ((marshal.loads, raw), (marshal.load, io.BytesIO(raw))):
        try:
            read(source)
        except (EOFError, ValueError) as error:
            print(type(error).__name__, str(error))

for text in ('a' * 254 + '\0', 'a' * 255 + '\x7f', 'a' * 255 + 'é'):
    raw = marshal.dumps(text, 4)
    print(raw[0] & 127, len(raw), marshal.loads(raw) == text)

# A writable export remains live, but a decoded bytes object owns its data.
file = io.BytesIO()
file.write(b'xx' + marshal.dumps(b'abc', 2) + tail)
file.seek(2)
with file.getbuffer() as view:
    view[7] = ord('X')
    value = marshal.load(file)
    view[7] = ord('Y')
    print(value, file.tell(), marshal.load(file), file.getvalue()[7:10])

# A failed read consumes the malformed digit or the available prefix only.
for raw in (b'l\3\0\0\0\1\0\0\x80more', b's\4\0\0\0abc', b'i\1\2'):
    file = io.BytesIO(b'xx' + raw)
    for start in (2, len(raw) + 5):
        file.seek(start)
        try:
            marshal.load(file)
        except (EOFError, ValueError) as error:
            print(str(error), file.tell(), file.read())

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

# Resume after a nested record. Singleton tags never reserve reference slots.
raw = b')\x17z\1x\xce\xd4\xc6\xe9\xff\xff\xff\xff' + b'r\0\0\0\0' * 18
file = io.BytesIO(raw + b'T')
values = marshal.load(file)
print(values[:5], values[5:], file.tell(), marshal.load(file))

# A reference to an unfinished tuple needs a fixup at the exact list index.
cycle = ([],)
cycle[0].extend([1] * 17 + [cycle] + [False] * 20)
values = marshal.loads(marshal.dumps(cycle))
print(values[0][16], values[0][17] is values, values[0][18:])

# Every singleton must leave the following shared object's slot unchanged.
for version in range(5):
    shared = [b'payload', -2**75, 'é']
    row = (None, True, False, StopIteration, Ellipsis, shared, shared)
    file = io.BytesIO()
    marshal.dump(row, file, version)
    end = file.tell()
    file.write(b'T')
    file.seek(0)
    values = marshal.load(file)
    print(version, values == row, values[5] is values[6], file.tell() == end, marshal.load(file))
