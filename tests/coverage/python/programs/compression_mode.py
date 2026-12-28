# Covers: stdlib.bz2 stdlib.lzma
import bz2
import io
import lzma

for factory in (bz2.BZ2File, lzma.LZMAFile):
    buf = io.BytesIO()
    for action in ('w', 'a'):
        with factory(buf, action) as writer:
            print(writer.mode, writer.write(b'data'))
        writer.close()
        print(writer.mode, writer.closed, buf.closed)
    buf.seek(0)
    with factory(buf, 'rb') as reader:
        print(reader.mode, reader.read())
    print(reader.mode, reader.closed, buf.closed)
