# Covers: stdlib.codecs
# Calls: stdlib.codecs.namereplace_errors
import codecs

print(codecs.lookup_error('namereplace') is codecs.namereplace_errors)
for text in ('AéΩ☃🦊', '\t\n\r\x00\x7f\x80', '가힣한글', '一龿豈𠀀', '\u0378\ue000\uffff\U0010ffff', '\U000e0100\U000e01ef', 'A\u0301\U0001f44d\U0001f3fd'):
    error = UnicodeEncodeError('ascii', text, 0, len(text), 'bad')
    print(codecs.namereplace_errors(error))
    print(codecs.ascii_encode(text, 'namereplace'))
    print(codecs.latin_1_encode(text, 'namereplace'))
print('Latin ñ / Greek π / 中'.encode('ascii', 'namereplace'))
print(codecs.encode('café 天空', 'latin-1', 'namereplace'))
print(codecs.getincrementalencoder('ascii')('namereplace').encode('☃'))
for start, end in ((-5, -1), (1, 3), (2, 0), (9, 9)):
    print(codecs.namereplace_errors(UnicodeEncodeError('ascii', 'a🙂éz', start, end, 'bad')))
for error in (UnicodeDecodeError('ascii', b'\xff', 0, 1, 'bad'), UnicodeTranslateError('é', 0, 1, 'bad'), ValueError('bad'), 1):
    try:
        print(codecs.namereplace_errors(error))
    except TypeError as caught:
        print(type(caught).__name__, str(caught))
print(codecs.namereplace_errors(UnicodeEncodeError('ascii', '', 0, 0, 'empty')))
original = codecs.namereplace_errors

def replacement(error):
    return ('<' + str(error.end - error.start) + '>', error.end)

codecs.register_error('namereplace', replacement)
print(codecs.lookup_error('namereplace') is replacement)
print(codecs.ascii_encode('Aé⛄z', 'namereplace'))
print(original(UnicodeEncodeError('ascii', 'Aé⛄z', 1, 3, 'bad')))
