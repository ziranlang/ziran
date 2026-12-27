# Covers: stdlib.codecs.lookup_error stdlib.codecs.strict_errors stdlib.codecs.ignore_errors stdlib.codecs.replace_errors stdlib.codecs.backslashreplace_errors stdlib.codecs.xmlcharrefreplace_errors
import codecs

encode = UnicodeEncodeError('ascii', 'aé★🌍z', 1, 4, 'bad')
decode = UnicodeDecodeError('utf-8', b'a\xce\xc0\x81', 1, 4, 'bad')
translate = UnicodeTranslateError('xé🌍', 0, 3, 'bad')
for name, handler in [('strict', codecs.strict_errors), ('ignore', codecs.ignore_errors),
                      ('replace', codecs.replace_errors), ('backslashreplace', codecs.backslashreplace_errors),
                      ('xmlcharrefreplace', codecs.xmlcharrefreplace_errors)]:
    print(name, codecs.lookup_error(name) is handler)
    for error in (encode, decode, translate, ValueError('no'), 1):
        try:
            print(handler(error))
        except Exception as caught:
            print(type(caught).__name__, caught is error, str(caught))
for encoding in ('ascii', 'latin-1', 'utf-8'):
    print(codecs.encode('aé★🌍', encoding, 'backslashreplace'))
    print(codecs.decode(b'x\xfe\xc3\xa9\xe2\x82', encoding, 'backslashreplace'))
    print(codecs.encode('aé★🌍', encoding, 'xmlcharrefreplace'))
try:
    codecs.lookup_error('missing')
except LookupError as error:
    print(str(error))
