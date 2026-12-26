# Covers: stdlib.tokenize stdlib.tabnanny stdlib.tokenize.open
# Calls: stdlib.io.TextIOWrapper.readlines stdlib.io.TextIOWrapper.seekable stdlib.tabnanny.check
import tokenize
import tabnanny
from pathlib import Path

for data in [b'# coding: latin-1\r\na = "\xe9"\r\n', b'\xef\xbb\xbfx = 32\n', b'\xce\xb1\xce\xb2=2\n# text\n', b'']:
    Path('source.py').write_bytes(data)
    with tokenize.open('source.py') as stream:
        print(stream.name, stream.mode, stream.encoding, stream.closed, stream.readable(), stream.writable(), stream.seekable())
        print(repr(stream.read(2)), stream.tell(), repr(stream.readline()), repr(stream.read()))
        print(stream.seek(0), stream.readlines())
        stream.seek(0)
        print(list(stream))
    print(stream.closed)
Path('bad tabs.py').write_text('if x:\n\tpass\n        y = 1\n')
print(tabnanny.check('bad tabs.py'))
tabnanny.filename_only = 1
print(tabnanny.check('bad tabs.py'))
tabnanny.verbose = 1
print(tabnanny.check('bad tabs.py'))
print(tabnanny.check('source.py'))
