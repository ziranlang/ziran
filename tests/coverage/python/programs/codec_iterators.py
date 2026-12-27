# Covers: stdlib.codecs.iterencode stdlib.codecs.iterdecode
import codecs

def pieces():
    for chunk in (b'', b'\xf0\x9f', b'\x8c\x8d!', b'x', b'\xe2'):
        print('chunk', chunk)
        yield chunk

stream = codecs.iterdecode(pieces(), 'utf-8', errors='replace')
print('ready')
print(next(stream), next(stream))
print(list(stream), list(stream))
print(list(codecs.iterencode(['', 'é', '', 'A', '🐍'], 'utf-8')))
print(list(codecs.iterencode('a★b', 'ascii', 'ignore')))
print(list(codecs.iterdecode([b'\xff', b'\x00'], 'latin-1')))
for stream in (codecs.iterdecode([b'\xe2'], 'utf8'), codecs.iterencode(['a'], 'unknown-codec')):
    print('created')
    try:
        next(stream)
    except (UnicodeDecodeError, LookupError) as error:
        print(type(error).__name__, str(error))
    print(next(stream, 'done'))
