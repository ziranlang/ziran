# Covers: stdlib.gzip.BadGzipFile stdlib.zlib.error
# Reads: stdlib.gzip.BadGzipFile.args stdlib.gzip.BadGzipFile.characters_written stdlib.gzip.BadGzipFile.errno stdlib.gzip.BadGzipFile.filename stdlib.gzip.BadGzipFile.filename2 stdlib.gzip.BadGzipFile.strerror stdlib.zlib.error.args
import gzip
import zlib

for error in (gzip.BadGzipFile(), gzip.BadGzipFile('short'), gzip.BadGzipFile(5, 'read error', 'in.gz', None, 'out')):
    print(error.args, error.errno, error.strerror, error.filename, error.filename2, str(error))
    error.characters_written = 7
    print(error.characters_written)
for failure in (zlib.error(), zlib.error('invalid', 5)):
    print(failure.args)
    failure.args = ('changed',)
    print(str(failure), failure.args)
