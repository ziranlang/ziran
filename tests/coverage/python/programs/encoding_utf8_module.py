# Covers: stdlib.encodings.utf_8
import codecs
import encodings
import io

utf8 = encodings.utf_8
info = utf8.getregentry()
print(utf8.__name__, info.name, info is utf8.getregentry())
print(utf8.encode is codecs.utf_8_encode, info.encode is utf8.encode, info.decode is utf8.decode)
print(utf8.IncrementalEncoder is info.incrementalencoder, utf8.IncrementalDecoder is info.incrementaldecoder)
print(utf8.StreamReader is info.streamreader, utf8.StreamWriter is info.streamwriter)
for text in ('', 'aé中🦊', 'one\r\ntwo'):
    data, used = utf8.encode(text)
    print(data, used, utf8.decode(data))
    encoder = utf8.IncrementalEncoder()
    decoder = utf8.IncrementalDecoder()
    print(encoder.encode(text, True), repr(decoder.decode(data[:2])), repr(decoder.decode(data[2:], True)))
    out = io.BytesIO()
    utf8.StreamWriter(out).write(text)
    out.seek(0)
    print(utf8.StreamReader(out).readlines())
for raw in (b'\xf0\x9f', b'\xc3x', b'\x80'):
    try:
        print(utf8.decode(raw))
    except UnicodeDecodeError as exc:
        print(exc.encoding, exc.start, exc.end, exc.reason)
    print(utf8.decode(input=raw, errors='replace'))
