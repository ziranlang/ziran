# Covers: stdlib.gzip.GzipFile stdlib.io.BytesIO stdlib.gzip.compress stdlib.gzip.GzipFile.myfileobj
# Reads: stdlib.gzip.GzipFile.closed stdlib.gzip.GzipFile.mtime
import gzip
import io

print(gzip.GzipFile.myfileobj is None)
source = io.BytesIO(gzip.compress(b'letters', mtime=7654321))
with gzip.GzipFile(fileobj=source) as reader:
    print(reader.closed, reader.myfileobj is None, reader.mtime)
    print(reader.read(3), reader.mtime, reader.read())
print(reader.closed, source.closed)
