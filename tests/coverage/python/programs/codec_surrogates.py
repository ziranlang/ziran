# Covers: stdlib.codecs.lookup_error
import codecs

handler = codecs.lookup_error('surrogatepass')
print(handler.__name__)
text = '😀\ud800\udc00x\udfff'
for encoding in ('utf-8', 'UTF8', 'utf_8', 'utf-16', 'utf16-be', 'utf_16_le', 'utf32', 'UTF-32-BE'):
    data, end = handler(UnicodeEncodeError(encoding, text, 1, 3, 'test'))
    print(encoding, data.hex(), end)
    value, pos = handler(UnicodeDecodeError(encoding, b'x' + data, 1, 2, 'test'))
    print(ord(value), pos)
    print(ord(handler(UnicodeDecodeError(encoding, b'x' + data, pos, pos + 1, 'test'))[0]))
raw, count = codecs.utf_8_encode(text, 'surrogatepass')
print(raw.hex(), count, text.encode('utf8', 'surrogatepass') == raw)
print([ord(c) for c in raw.decode('utf8', 'surrogatepass')])
for stop in (5, 6, 7):
    result, used = codecs.utf_8_decode(raw[:stop], 'surrogatepass', False)
    print(used, [ord(c) for c in result])
for bad in (b'\xed\xb0', b'\xed\xa0!', b'\xff', b'\xc0\x80'):
    try:
        bad.decode('utf8', 'surrogatepass')
    except UnicodeDecodeError as exc:
        print(exc.start, exc.end, exc.reason)
for error in (UnicodeEncodeError('ascii', text, 1, 2, 'test'),
              UnicodeEncodeError('utf8', text, 1, 4, 'test'),
              UnicodeDecodeError('utf8', b'abc', 0, 1, 'test'),
              UnicodeTranslateError('a', 0, 1, 'test')):
    try:
        handler(error)
    except Exception as exc:
        print(type(exc).__name__, exc is error)
