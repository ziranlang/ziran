# Covers: stdlib.codecs.open
import codecs

for name in ('utf-8', 'latin1', 'ascii'):
    with codecs.open('message', 'w', encoding=name, errors='replace') as stream:
        print(stream.encoding, stream.write('¡Hola 🌍!\r\n'))
        print(stream.writelines(['one\n', 'last']))
    with codecs.open('message', 'rb') as raw:
        print(raw.read())
    with codecs.open('message', 'rb', name) as stream:
        print(stream.encoding, stream.read(1), stream.readline(), stream.readlines())
        print(stream.seek(0), stream.read())
with codecs.open('message', 'w') as stream:
    print(stream.write('plain'))
with codecs.open('message') as stream:
    print(stream.read())
try:
    codecs.open('message', encoding='not-a-codec')
except LookupError as error:
    print(str(error))
