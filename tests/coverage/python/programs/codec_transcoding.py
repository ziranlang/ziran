# Covers: stdlib.codecs.EncodedFile stdlib.codecs.StreamRecoder
# Calls: stdlib.codecs.StreamRecoder.read stdlib.codecs.StreamRecoder.readline stdlib.codecs.StreamRecoder.readlines stdlib.codecs.StreamRecoder.reset stdlib.codecs.StreamRecoder.seek stdlib.codecs.StreamRecoder.write stdlib.codecs.StreamRecoder.writelines
import codecs
import io

source = io.BytesIO()
transcoded = codecs.EncodedFile(source, 'utf-8', 'latin-1', errors='replace')
print(isinstance(transcoded, codecs.StreamRecoder), transcoded.data_encoding, transcoded.file_encoding)
print(transcoded.write('é☃\n'.encode()), transcoded.writelines([b'\xc3', b'\xb1!\r\n', b'tail']))
print(source.getvalue(), transcoded.reset(), transcoded.seek(0))
print(transcoded.read(1), transcoded.readline(), transcoded.readlines(), transcoded.read())
print(transcoded.seek(0), transcoded.readlines())
explicit = codecs.StreamRecoder(source, codecs.getencoder('utf8'), codecs.getdecoder('utf8'), codecs.getreader('latin1'), codecs.getwriter('latin1'))
print(explicit.seek(0), explicit.read(), explicit.read(), explicit.seek(0), list(explicit))
