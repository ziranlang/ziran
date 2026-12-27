# Covers: stdlib.os.fdopen builtin.open stdlib.os.dup stdlib.os.pread
import os

for mode in ('r', 'r+b', 'wb', 'w+b', 'x', 'a', 'a+b'):
    fd = os.open('file', os.O_RDWR | os.O_CREAT | os.O_TRUNC, 0o640)
    os.write(fd, b'abcdef')
    os.lseek(fd, 2, 0)
    with os.fdopen(fd, mode, closefd=False) as f:
        print(f.name == fd, f.fileno() == fd, f.mode, f.tell(), os.fstat(fd).st_size)
        print(f.readable(), f.writable(), f.seekable())
        if f.writable():
            f.seek(1)
            f.write(b'B' if 'b' in mode else 'B')
            f.flush()
    print(f.closed, os.pread(fd, 8, 0))
    os.close(fd)
fd = os.open('file', os.O_RDWR)
other = os.dup(fd)
with os.fdopen(fd=fd, mode='rb+', buffering=0) as stream:
    print(stream.closefd, stream.read(2), os.read(other, 1))
    print(stream.write(b'!'), stream.tell(), stream.truncate(5))
    print(os.lseek(other, 0, 0), stream.read())
with open(other, 'rb', closefd=False) as f:
    print(f.seek(0), f.read())
os.close(other)
for bad in ('string', -1, fd, 2.5):
    try:
        os.fdopen(bad)
    except (OSError, TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
reader, writer = os.pipe()
with os.fdopen(writer, 'w', encoding='utf8') as output:
    print(output.seekable(), output.write('one\r\ntwo\n'))
with os.fdopen(reader) as source:
    print(source.seekable(), repr(source.readline()), repr(source.read()))
reader, writer = os.pipe()
with os.fdopen(reader, 'rb', closefd=False) as source:
    for method in (source.tell, lambda: source.seek(0)):
        try:
            method()
        except OSError as error:
            print(type(error).__name__, str(error))
try:
    os.fdopen(reader, 'rb+', closefd=False)
except OSError as error:
    print(type(error).__name__, str(error))
os.close(reader)
os.close(writer)
for mode, buffering in (('rb', 0), ('rb', -1), ('r', -1)):
    reader, writer = os.pipe2(os.O_NONBLOCK)
    with os.fdopen(reader, mode, buffering) as f:
        for read in (f.read, f.readline):
            for data in (b'', b'ab', b'\n'):
                os.write(writer, data)
                try:
                    print(repr(read()))
                except (OSError, TypeError) as error:
                    print(type(error).__name__, str(error))
    os.close(writer)
