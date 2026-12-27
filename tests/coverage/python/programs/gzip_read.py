# Covers: stdlib.gzip.GzipFile stdlib.gzip.compress stdlib.io.BytesIO
# Calls: stdlib.gzip.GzipFile.read stdlib.gzip.GzipFile.read1 stdlib.gzip.GzipFile.readinto stdlib.gzip.GzipFile.readinto1 stdlib.gzip.GzipFile.peek stdlib.gzip.GzipFile.seek stdlib.gzip.GzipFile.tell stdlib.gzip.GzipFile.readline stdlib.gzip.GzipFile.readlines stdlib.gzip.GzipFile.rewind stdlib.gzip.GzipFile.readable stdlib.gzip.GzipFile.writable stdlib.gzip.GzipFile.seekable stdlib.gzip.GzipFile.isatty stdlib.gzip.GzipFile.close
import gzip
import io

contents = b'alpha\nbeta\ngamma\nlast'
source = io.BytesIO(gzip.compress(contents, mtime=123))
reader = gzip.GzipFile(fileobj=source, mode='rb')
print(reader.readable(), reader.writable(), reader.seekable(), reader.isatty())
print(reader.peek(3), reader.tell(), reader.read(2), reader.read1(4))
target = bytearray(3)
print(reader.readinto(target), bytes(target), reader.readinto1(target), bytes(target))
print(reader.seek(-1, 1), reader.readline(2), reader.readlines())
print(reader.rewind(), reader.tell(), reader.readlines(7), reader.read())
print(reader.seek(-4, 2), reader.read(), reader.seek(100), reader.read(1))
print(reader.close(), reader.close(), source.closed)
try:
    reader.read()
except ValueError as error:
    print(str(error))
