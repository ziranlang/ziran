# Covers: stdlib.codecs stdlib._codecs stdlib.encodings
# Calls: stdlib.codecs.decode stdlib.codecs.encode stdlib.encodings.normalize_encoding
import codecs
import _codecs
import encodings

print(encodings.normalize_encoding('  UTF -- 8  '), encodings.normalize_encoding(b'a.b + c'))
encoded, size = _codecs.utf_8_encode('café 🐍')
print(size, list(encoded), codecs.decode(encoded))
print(_codecs.utf_8_decode(encoded[:-1]), _codecs.utf_8_decode(encoded))
print(list(codecs.encode('é', 'latin-1')), codecs.decode(b'\xff', 'iso8859-1'))
print(list(codecs.encode('a🐍b', 'ascii', 'replace')), codecs.decode(b'a\xffb', 'ascii', 'ignore'))
print(codecs.decode(b'a\xf0\x9fb', 'utf-8', 'replace'))
try:
    codecs.decode(b'\xff')
except UnicodeDecodeError:
    print('invalid input')
try:
    codecs.encode('é', 'ascii')
except UnicodeEncodeError:
    print('out of range')
