# Covers: stdlib.codecs.register stdlib.codecs.lookup stdlib.codecs.CodecInfo
import codecs

def encode(text, errors='strict'):
    return codecs.ascii_encode(text[::-1], errors)

def decode(raw, errors='strict'):
    text, used = codecs.ascii_decode(raw, errors)
    return text[::-1], used

def search(name):
    print('search', name)
    if name == 'my_reverse':
        return codecs.CodecInfo(encode, decode, name='reverse')
    if name == 'malformed':
        return 123

print(codecs.register(search))
info = codecs.lookup('My-Reverse')
print(info.name, info is codecs.lookup('my  reverse'))
print(codecs.encode('hi!', 'my_reverse'), codecs.decode(b'?ko', 'My reverse'))
print(codecs.getencoder('my-reverse')('ábc', 'replace'), codecs.getdecoder('my-reverse')(b'abc'))
print(codecs.getreader('my-reverse'), codecs.getwriter('my-reverse'))
try:
    codecs.getincrementaldecoder('My-Reverse')
except LookupError as error:
    print(str(error))
for name in ('no--codec', 'No.CODEC', 'malformed', 'bad\x00name'):
    try:
        codecs.lookup(name)
    except (LookupError, TypeError, ValueError) as error:
        print(type(error).__name__, str(error))
try:
    codecs.register(None)
except TypeError as error:
    print(str(error))
