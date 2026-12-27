# Covers: stdlib.codecs.register_error stdlib.codecs.lookup_error
import codecs

def handler(error):
    print(type(error).__name__, error.encoding, error.object, error.start, error.end, error.reason)
    return '<bad>', error.end

def as_bytes(error):
    return b'\x88', -1

print(codecs.register_error('marker', handler), codecs.lookup_error('marker') is handler)
for name in ('ascii', 'latin-1', 'utf8'):
    print(codecs.encode('Aé🌍!★Z', name, 'marker'))
    print(codecs.decode(b'A\xc3\xa9\xf0\x90\x82!\xffZ', name, 'marker'))
print(list(codecs.iterdecode([b'a\xf0', b'\x90\x80', b'X\xff', b'\xc3'], 'utf8', 'marker')))
print(codecs.register_error('marker', as_bytes), codecs.lookup_error('marker') is as_bytes)
print(codecs.ascii_encode('Aé🌍Z', 'marker'))
for response in (None, (1, 2), ('text', 99), ('', -8)):
    def broken(error):
        return response
    codecs.register_error('broken', broken)
    for encoder, value in ((codecs.ascii_encode, 'é'), (codecs.ascii_decode, b'\xff')):
        try:
            print(encoder(value, 'broken'))
        except (TypeError, IndexError) as error:
            print(str(error))
try:
    codecs.register_error('missing', None)
except TypeError as error:
    print(str(error))
