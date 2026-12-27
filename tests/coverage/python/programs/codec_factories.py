# Covers: stdlib.codecs.getdecoder stdlib.codecs.getencoder
import codecs as c

for name, text in (('UTF-8', 'á★🐍'), ('646', 'plain'), ('iso-8859-1', 'café')):
    encode, decode = c.getencoder(name), c.getdecoder(name)
    data, used = encode(text)
    print(name, data, used, decode(data), encode('é★', 'replace'))
print(c.getencoder('utf8') is c.getencoder('utf-8'), c.getdecoder('ascii') is c.ascii_decode)
print(c.getdecoder('utf8')(b'a\xf0\x9f', 'replace'))
print(c.getdecoder('us-ascii')(b'caf\xe9', 'ignore'))
for factory in (c.getencoder, c.getdecoder):
    try:
        factory('unknown-code-set')
    except LookupError as e:
        print(str(e))
print(c.getdecoder(encoding='UTF8')(input=b'data', errors='strict'))
for op in (c.getdecoder, c.getencoder, c.getdecoder('utf-8')):
    for args in ((), ('utf8', 'ascii', 1)):
        try:
            op(*args)
        except TypeError as error:
            print(str(error))
for factory in (c.getencoder, c.getdecoder):
    try:
        factory(12)
    except TypeError as error:
        print(str(error))
