# Covers: stdlib.lzma
from io import BytesIO
import lzma

for kw in ({'mode': ''}, {'mode': 'rt'}, {'preset': 1}, {'check': 1}):
    try:
        lzma.LZMAFile(BytesIO(), **kw)
    except ValueError as exc:
        print(str(exc))
for kw in ({'mode': 'rbt'}, {'encoding': 'ascii'}, {'newline': '\n'}, {'errors': 'strict'}):
    try:
        lzma.open(BytesIO(), **kw)
    except ValueError as exc:
        print(str(exc))
for data in (b'bad data', lzma.compress(b'hi')[:-1], lzma.compress(b'hi') + b'bad suffix'):
    try:
        with lzma.LZMAFile(BytesIO(data)) as source:
            print(source.read())
    except (EOFError, lzma.LZMAError) as exc:
        print(type(exc).__name__, str(exc))
