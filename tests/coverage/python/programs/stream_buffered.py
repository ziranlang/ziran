# Covers: stdlib.io.BufferedReader stdlib.io.BufferedRandom stdlib.io.BufferedWriter stdlib.io.BytesIO
# Calls: stdlib.io.BufferedRandom.close stdlib.io.BufferedRandom.detach stdlib.io.BufferedRandom.fileno stdlib.io.BufferedRandom.isatty stdlib.io.BufferedRandom.peek stdlib.io.BufferedRandom.read stdlib.io.BufferedRandom.read1 stdlib.io.BufferedRandom.readinto stdlib.io.BufferedRandom.readinto1 stdlib.io.BufferedRandom.readline stdlib.io.BufferedRandom.readlines stdlib.io.BufferedRandom.seek stdlib.io.BufferedRandom.tell stdlib.io.BufferedRandom.truncate stdlib.io.BufferedRandom.writelines stdlib.io.BufferedReader.close stdlib.io.BufferedReader.detach stdlib.io.BufferedReader.flush stdlib.io.BufferedReader.isatty stdlib.io.BufferedReader.peek stdlib.io.BufferedReader.read1 stdlib.io.BufferedReader.readable stdlib.io.BufferedReader.readinto stdlib.io.BufferedReader.readinto1 stdlib.io.BufferedReader.readline stdlib.io.BufferedReader.readlines stdlib.io.BufferedReader.seekable stdlib.io.BufferedReader.tell stdlib.io.BufferedReader.truncate stdlib.io.BufferedReader.writable stdlib.io.BufferedReader.write stdlib.io.BufferedReader.writelines stdlib.io.BufferedWriter.close stdlib.io.BufferedWriter.detach stdlib.io.BufferedWriter.fileno stdlib.io.BufferedWriter.flush stdlib.io.BufferedWriter.isatty stdlib.io.BufferedWriter.read stdlib.io.BufferedWriter.read1 stdlib.io.BufferedWriter.readable stdlib.io.BufferedWriter.readinto stdlib.io.BufferedWriter.readinto1 stdlib.io.BufferedWriter.readline stdlib.io.BufferedWriter.readlines stdlib.io.BufferedWriter.seek stdlib.io.BufferedWriter.seekable stdlib.io.BufferedWriter.tell stdlib.io.BufferedWriter.truncate stdlib.io.BufferedWriter.writable stdlib.io.BufferedWriter.writelines
import io


def attempt(fn):
    try:
        print(fn())
    except (OSError, ValueError, AttributeError) as error:
        print(type(error).__name__, str(error))


for cls in (io.BufferedReader, io.BufferedRandom, io.BufferedWriter):
    raw = io.BytesIO(b'ab\ncd\nef\n')
    s = cls(raw, 4)
    print(cls.__name__, s.readable(), s.writable(), s.seekable(), s.isatty())
    attempt(lambda: s.fileno())
    if s.readable():
        print(s.peek(1), s.tell(), raw.tell())
        print(s.read(1), s.read1(10), s.tell(), raw.tell())
        print(s.seek(0), s.readline(), s.readlines())
        target = bytearray(b'----')
        print(s.seek(1), s.readinto(target), bytes(target))
        print(s.readinto1(target), bytes(target), s.tell())
    else:
        attempt(lambda: s.read(2))
        attempt(lambda: s.read1(1))
        attempt(lambda: s.readinto(bytearray(2)))
        attempt(lambda: s.readinto1(bytearray(2)))
        attempt(lambda: s.readline())
        attempt(lambda: s.readlines())
    if s.writable():
        print(s.seek(0), s.write(b'XY'), s.tell(), raw.getvalue())
        print(s.writelines([b'Z', b'!']), s.tell(), raw.getvalue())
        print(s.flush(), raw.getvalue(), s.truncate(3), s.tell())
    else:
        attempt(lambda: s.write(b'ab'))
        attempt(lambda: s.writelines([b'---']))
        attempt(lambda: s.truncate(1))
        print(s.flush())
    print(s.detach() is raw, raw.closed)
    attempt(lambda: s.tell())
    other = cls(raw)
    print(other.close(), other.closed, raw.closed)

raw = io.BytesIO(b'1234567')
reader = io.BufferedReader(raw, 4)
small = bytearray(2)
print(reader.readinto1(small), raw.tell(), reader.peek())
print(reader.readinto1(small), reader.tell(), raw.tell())
print(reader.readinto1(small), reader.tell(), raw.tell())
