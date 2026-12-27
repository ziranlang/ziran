# Covers: stdlib.codecs.getreader stdlib.codecs.getwriter stdlib.codecs.StreamReaderWriter
# Calls: stdlib.codecs.StreamReaderWriter.read stdlib.codecs.StreamReaderWriter.readline stdlib.codecs.StreamReaderWriter.readlines stdlib.codecs.StreamReaderWriter.reset stdlib.codecs.StreamReaderWriter.seek stdlib.codecs.StreamReaderWriter.write stdlib.codecs.StreamReaderWriter.writelines
import codecs
import io

for encoding in ('utf-8', 'ascii', 'latin-1'):
    source = io.BytesIO()
    stream = codecs.StreamReaderWriter(source, codecs.getreader(encoding), codecs.getwriter(encoding), errors='replace')
    print(stream.write('á🌍\r\n'), stream.writelines(['two\n', 'last']), source.getvalue())
    print(stream.reset(), stream.seek(0), stream.read(1), stream.readline())
    print(stream.readlines(), stream.read(), stream.seek(0), stream.read())
    print(stream.seek(0), stream.readline(), stream.read(2), stream.read())
