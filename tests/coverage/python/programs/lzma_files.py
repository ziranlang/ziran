# Covers: stdlib.lzma
import io
import lzma

buf = io.BytesIO()
with lzma.LZMAFile(buf, 'wb', format=lzma.FORMAT_ALONE, preset=0) as writer:
    print(writer.mode, writer.closed, writer.seekable(), writer.writable())
    print(writer.write(bytearray(b'one\n')), writer.tell())
    print(writer.writelines([b'two\n', memoryview(b'three\n')]), writer.tell())
    writer.flush()
print(buf.closed, writer.closed, writer.mode)
writer.close()
with lzma.open(buf, 'ab', check=lzma.CHECK_SHA256, preset=1) as writer:
    print(writer.write(b'four\n'), writer.tell())
buf.seek(0)
with lzma.open(buf) as reader:
    print(reader.mode, reader.readable(), reader.seekable())
    print(reader.peek(2)[:3], reader.tell(), reader.readline())
    target = bytearray(3)
    print(reader.readinto(target), bytes(target), reader.tell())
    print(reader.seek(-3, 1), reader.readline())
    print(reader.seek(-5, 2), reader.read1(3), reader.read(), reader.tell())
    print(reader.seek(0), reader.readlines(6), list(reader))
print(reader.closed, buf.closed)
try:
    reader.tell()
except ValueError as exc:
    print(str(exc))
