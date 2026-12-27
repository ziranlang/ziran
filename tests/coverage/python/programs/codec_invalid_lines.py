# Covers: stdlib.codecs.getreader stdlib.codecs.getincrementaldecoder
import codecs
import io

for encoding in ('ascii', 'utf-8'):
    for data in (b'line\ntext\xff', b'line\n\xff', b'ab\xffcd', b'A\xc3', b'a\r\nb\xf0\x9f\x80Z'):
        reader = codecs.getreader(encoding)(io.BytesIO(data))
        try:
            print(repr(reader.readline()))
            print(repr(reader.read()))
        except UnicodeDecodeError as error:
            print(error.encoding, error.start, error.end, error.reason, error.object, str(error))
for mode in ('strict', 'ignore', 'replace'):
    for data in (b'\xed\xa0', b'pre\xed\xbf', b'\xc2\xed\xa0'):
        decoder = codecs.getincrementaldecoder('utf-8')(mode)
        try:
            print(repr(decoder.decode(data)), decoder.getstate())
            print(repr(decoder.decode(b'\x80', final=True)), decoder.getstate())
        except UnicodeDecodeError as error:
            print(error.object, error.start, error.end, error.reason)
