# Covers: stdlib.bz2
import bz2
import io

stream = io.BytesIO()
with bz2.BZ2File(stream, 'wb', compresslevel=1) as out:
    print(out.closed, out.mode, out.writable(), out.readable(), out.seekable())
    print(out.write(b'one\n'), out.write(memoryview(b'two\n')), out.tell())
    print(out.writelines([b'thr', b'ee\n']), out.tell())
    try:
        out.seek(0)
    except io.UnsupportedOperation as err:
        print(str(err))
    out.flush()
print(out.closed, stream.closed, stream.getvalue()[:4])
out.close()
with bz2.open(stream, 'ab') as more:
    print(more.tell(), more.write(bytearray(b'four\n')))
stream.seek(0)
with bz2.open(stream) as inp:
    print(inp.mode, inp.readable(), inp.writable(), inp.seekable())
    print(inp.peek(2)[:3], inp.tell(), inp.readline(), inp.tell())
    target = bytearray(3)
    print(inp.readinto(target), bytes(target), inp.tell())
    print(inp.seek(-3, 1), inp.readline())
    print(inp.seek(-5, 2), inp.read1(3), inp.read(), inp.tell())
    print(inp.seek(0), inp.readlines(6), list(inp))
    try:
        inp.write(b'no')
    except io.UnsupportedOperation as err:
        print(str(err))
print(stream.closed, inp.closed)
try:
    inp.tell()
except ValueError as err:
    print(str(err))
