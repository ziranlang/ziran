# Covers: stdlib.codecs.lookup stdlib.codecs.CodecInfo
# Calls: stdlib.codecs.CodecInfo.count stdlib.codecs.CodecInfo.index
import codecs

for name in ('utf-8', 'ascii', 'latin-1'):
    info = codecs.lookup(name)
    print(type(info).__name__, isinstance(info, codecs.CodecInfo), len(info), info.name)
    print(info is codecs.lookup(name.upper()), info.encode is codecs.getencoder(name), info.decode is info[1])
    print(info.streamreader is codecs.getreader(name), info.streamwriter is info[-1])
    print(info.incrementalencoder is codecs.getincrementalencoder(name), info.incrementaldecoder is codecs.getincrementaldecoder(name))
    print(info.encode('á★', 'replace'), info.decode(b'\xc3\xa1', 'ignore'))
info = codecs.CodecInfo(codecs.ascii_encode, decode=codecs.ascii_decode, name='local')
print(info.name, info.count(None), info.index(None, 3), info.index(codecs.ascii_decode))
print(info.incrementaldecoder, info.incrementalencoder, info[0]('ok'), info[1](b'test'))
print(codecs.lookup('UTF8') is codecs.lookup('UTF-8'), codecs.lookup('uTf--8') is codecs.lookup('utf-8'))
for factory in (codecs.lookup, codecs.register, codecs.CodecInfo, codecs.iterencode, codecs.iterdecode):
    for args in ((), (1, 2, 3, 4, 5, 6, 7, 8)):
        try:
            factory(*args)
        except TypeError as error:
            print(str(error))
