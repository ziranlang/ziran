# Covers: stdlib.io.FileIO stdlib.io.RawIOBase
# Calls: stdlib.io.FileIO.close stdlib.io.FileIO.fileno stdlib.io.FileIO.flush stdlib.io.FileIO.isatty stdlib.io.FileIO.read stdlib.io.FileIO.readable stdlib.io.FileIO.readall stdlib.io.FileIO.readinto stdlib.io.FileIO.readline stdlib.io.FileIO.readlines stdlib.io.FileIO.seek stdlib.io.FileIO.seekable stdlib.io.FileIO.tell stdlib.io.FileIO.truncate stdlib.io.FileIO.writable stdlib.io.FileIO.write stdlib.io.FileIO.writelines
import io

with io.FileIO('sample.bin', 'w+') as raw:
    print(isinstance(raw, io.RawIOBase), raw.name, raw.fileno() >= 0, raw.isatty())
    print(raw.readable(), raw.writable(), raw.seekable())
    print(raw.write(b'line\n'), raw.writelines([b'bb\n', b'cc\n']), raw.tell(), raw.flush())
    print(raw.seek(0), raw.readline(), raw.readlines())
    print(raw.seek(1), raw.read(3), raw.readall())
    print(raw.seek(0), raw.read(2))
    target = bytearray(4)
    print(raw.readinto(target), bytes(target), raw.tell())
    print(raw.truncate(3), raw.tell(), raw.truncate(8), raw.tell())
    raw.seek(0)
    print(raw.read())
    print(raw.truncate(5), raw.seek(1), raw.truncate(), raw.tell())
print(raw.closed, raw.close())
with io.FileIO('sample.bin', 'a') as out:
    print(out.write(b'goo'), out.tell())
with io.FileIO('sample.bin') as item:
    print(item.read())
    try:
        item.truncate(2)
    except io.UnsupportedOperation as error:
        print(type(error).__name__, str(error))
