# Covers: stdlib.codecs.IncrementalDecoder stdlib.codecs.IncrementalEncoder stdlib.codecs.getincrementaldecoder stdlib.codecs.getincrementalencoder
import codecs as c

for name in ('utf-8', 'us-ascii', 'latin-1'):
    encoder = c.getincrementalencoder(name)
    decoder = c.getincrementaldecoder(name)
    write = encoder(errors='replace')
    read = decoder('replace')
    print(encoder is c.getincrementalencoder(name), decoder is c.getincrementaldecoder(name))
    print(isinstance(write, c.IncrementalEncoder), isinstance(read, c.IncrementalDecoder))
    print(write.errors, write.getstate(), read.errors, read.getstate())
    data = write.encode('café🐍', final=True)
    print(data, write.reset(), write.setstate(0), write.getstate())
    print(read.decode(data[:2]), read.decode(data[2:], final=True), read.getstate())
    print(read.reset(), read.setstate((b'', 0)), read.getstate())
    write.errors = 'ignore'
    print(write.encode('café🐍'))

read = c.getincrementaldecoder('utf8')()
print(read.decode(b'first:\xf0\x9f'))
state = read.getstate()
print(state, read.decode(b'\x90'), read.getstate(), read.decode(b'\x8d!'))
print(read.setstate(state), read.decode(b'\x8c\x8d', final=True))
print(read.decode(b'\xc3'), read.getstate(), read.reset(), read.decode(b'fresh', True))
print(read.decode(b'\xe2'))
try:
    read.decode(b'', final=True)
except UnicodeDecodeError as error:
    print(type(error).__name__, read.getstate())
read.errors = 'replace'
print(read.decode(b'', final=True), read.getstate())
