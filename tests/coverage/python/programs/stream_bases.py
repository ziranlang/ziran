# Covers: stdlib.io.IOBase stdlib.io.RawIOBase stdlib.io.BufferedIOBase stdlib.io.TextIOBase
# Calls: stdlib.io.BufferedIOBase.close stdlib.io.BufferedIOBase.detach stdlib.io.BufferedIOBase.fileno stdlib.io.BufferedIOBase.flush stdlib.io.BufferedIOBase.isatty stdlib.io.BufferedIOBase.read stdlib.io.BufferedIOBase.read1 stdlib.io.BufferedIOBase.readable stdlib.io.BufferedIOBase.readinto stdlib.io.BufferedIOBase.readinto1 stdlib.io.BufferedIOBase.readline stdlib.io.BufferedIOBase.readlines stdlib.io.BufferedIOBase.seek stdlib.io.BufferedIOBase.seekable stdlib.io.BufferedIOBase.tell stdlib.io.BufferedIOBase.truncate stdlib.io.BufferedIOBase.writable stdlib.io.BufferedIOBase.write stdlib.io.BufferedIOBase.writelines stdlib.io.IOBase.close stdlib.io.IOBase.fileno stdlib.io.IOBase.flush stdlib.io.IOBase.isatty stdlib.io.IOBase.readable stdlib.io.IOBase.readline stdlib.io.IOBase.readlines stdlib.io.IOBase.seek stdlib.io.IOBase.seekable stdlib.io.IOBase.tell stdlib.io.IOBase.truncate stdlib.io.IOBase.writable stdlib.io.IOBase.writelines stdlib.io.RawIOBase.close stdlib.io.RawIOBase.fileno stdlib.io.RawIOBase.flush stdlib.io.RawIOBase.isatty stdlib.io.RawIOBase.read stdlib.io.RawIOBase.readable stdlib.io.RawIOBase.readall stdlib.io.RawIOBase.readinto stdlib.io.RawIOBase.readline stdlib.io.RawIOBase.readlines stdlib.io.RawIOBase.seek stdlib.io.RawIOBase.seekable stdlib.io.RawIOBase.tell stdlib.io.RawIOBase.truncate stdlib.io.RawIOBase.writable stdlib.io.RawIOBase.write stdlib.io.RawIOBase.writelines stdlib.io.TextIOBase.close stdlib.io.TextIOBase.detach stdlib.io.TextIOBase.fileno stdlib.io.TextIOBase.flush stdlib.io.TextIOBase.isatty stdlib.io.TextIOBase.read stdlib.io.TextIOBase.readable stdlib.io.TextIOBase.readline stdlib.io.TextIOBase.readlines stdlib.io.TextIOBase.seek stdlib.io.TextIOBase.seekable stdlib.io.TextIOBase.tell stdlib.io.TextIOBase.truncate stdlib.io.TextIOBase.writable stdlib.io.TextIOBase.write stdlib.io.TextIOBase.writelines
import io


def check(operation):
    try:
        print(operation())
    except Exception as exc:
        print(type(exc).__name__, str(exc))


for cls in (io.IOBase, io.RawIOBase, io.BufferedIOBase, io.TextIOBase):
    s = cls()
    print(cls.__name__, s.closed, isinstance(s, io.IOBase))
    print(s.readable(), s.writable(), s.seekable(), s.isatty(), s.flush())
    check(lambda: s.fileno())
    check(lambda: s.seek(1))
    check(lambda: s.tell())
    check(lambda: s.truncate(1))
    check(lambda: s.readline())
    check(lambda: s.readlines())
    check(lambda: s.writelines([]))
    check(lambda: s.writelines([b'one']))
    if cls is not io.IOBase:
        check(lambda: s.read(3))
        check(lambda: s.write('data' if cls is io.TextIOBase else b'abc'))
    if cls is io.RawIOBase:
        check(lambda: s.readall())
    if cls is io.RawIOBase or cls is io.BufferedIOBase:
        check(lambda: s.readinto(bytearray(2)))
    if cls is io.BufferedIOBase:
        check(lambda: s.read1(3))
        check(lambda: s.readinto1(bytearray(2)))
    if cls is io.BufferedIOBase or cls is io.TextIOBase:
        check(lambda: s.detach())
    print(s.close(), s.closed, s.close())
    check(lambda: s.isatty())
    check(lambda: s.flush())
    check(lambda: s.readable())
    check(lambda: s.writable())
    check(lambda: s.seekable())
    check(lambda: s.writelines([]))
