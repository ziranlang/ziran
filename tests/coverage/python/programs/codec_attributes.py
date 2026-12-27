# Covers: stdlib.codecs.EncodedFile stdlib.codecs.StreamReaderWriter stdlib.codecs.StreamReaderWriter.encoding stdlib.codecs.StreamRecoder.data_encoding stdlib.codecs.StreamRecoder.file_encoding
import codecs
import io

print(codecs.StreamReaderWriter.encoding, codecs.StreamRecoder.data_encoding, codecs.StreamRecoder.file_encoding)
source = io.BytesIO(b'hi\n')
stream = codecs.StreamReaderWriter(source, codecs.getreader('ascii'), codecs.getwriter('ascii'))
print(stream.encoding, stream.read())
for data, file in (('utf8', None), ('ascii', 'utf-8'), ('latin-1', 'ascii')):
    stream = codecs.EncodedFile(source, data, file)
    stream.seek(0)
    print(stream.data_encoding, stream.file_encoding, stream.read())
