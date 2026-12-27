# Covers: stdlib.io.BufferedRWPair
# Calls: stdlib.io.BufferedRWPair.close stdlib.io.BufferedRWPair.detach stdlib.io.BufferedRWPair.fileno stdlib.io.BufferedRWPair.flush stdlib.io.BufferedRWPair.isatty stdlib.io.BufferedRWPair.peek stdlib.io.BufferedRWPair.read stdlib.io.BufferedRWPair.read1 stdlib.io.BufferedRWPair.readable stdlib.io.BufferedRWPair.readinto stdlib.io.BufferedRWPair.readinto1 stdlib.io.BufferedRWPair.readline stdlib.io.BufferedRWPair.readlines stdlib.io.BufferedRWPair.seek stdlib.io.BufferedRWPair.seekable stdlib.io.BufferedRWPair.tell stdlib.io.BufferedRWPair.truncate stdlib.io.BufferedRWPair.writable stdlib.io.BufferedRWPair.write stdlib.io.BufferedRWPair.writelines
import io

reader = io.BytesIO(b'abc\ndef\nghi\njkl\nmn\n')
writer = io.BytesIO()
pair = io.BufferedRWPair(reader, writer, 4)
print(pair.readable(), pair.writable(), pair.seekable(), pair.isatty())
print(pair.peek(3), pair.read(1), pair.read1(8), pair.readline())
block = bytearray(3)
print(pair.readinto(block), bytes(block), pair.readinto1(block), bytes(block))
print(pair.readlines())
print(pair.write(b'xx'), pair.writelines([b'a', b'b']), writer.getvalue())
print(pair.flush(), writer.getvalue())
for op in (lambda: pair.seek(0), lambda: pair.tell(), lambda: pair.truncate(1),
           lambda: pair.fileno(), lambda: pair.detach()):
    try:
        print(op())
    except OSError as error:
        print(type(error).__name__, str(error))
print(pair.close(), reader.closed, writer.closed)
