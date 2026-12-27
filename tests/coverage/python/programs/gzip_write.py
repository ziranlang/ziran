# Covers: stdlib.gzip.GzipFile stdlib.gzip.decompress stdlib.io.BytesIO
# Calls: stdlib.gzip.GzipFile.write stdlib.gzip.GzipFile.writelines stdlib.gzip.GzipFile.flush stdlib.gzip.GzipFile.detach stdlib.gzip.GzipFile.truncate stdlib.gzip.GzipFile.fileno
import gzip
import io

target = io.BytesIO()
with gzip.GzipFile('data.gz', 'wb', 1, target, mtime=27) as writer:
    print(writer.mode, writer.name, writer.readable(), writer.writable())
    print(target.getvalue())
    print(writer.write(b'first\n'), writer.tell(), writer.flush())
    print(writer.writelines([b'second\n', b'third']), writer.tell())
    try:
        writer.read()
    except OSError as exc:
        print(exc.errno, exc.strerror)
    try:
        writer.fileno()
    except io.UnsupportedOperation as exc:
        print(type(exc).__name__, str(exc))
    try:
        writer.detach()
    except io.UnsupportedOperation as exc:
        print(type(exc).__name__, str(exc))
    try:
        writer.truncate()
    except io.UnsupportedOperation as exc:
        print(type(exc).__name__, str(exc))
print(target.closed, gzip.decompress(target.getvalue()))
