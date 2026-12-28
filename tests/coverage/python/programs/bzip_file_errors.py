# Covers: stdlib.bz2
import bz2
from io import BytesIO

for mode in ('rw', 'rbt', 'b', 'q'):
    try:
        bz2.open(BytesIO(), mode)
    except ValueError as err:
        print(str(err))
for keyword in ('encoding', 'errors', 'newline'):
    try:
        bz2.open(BytesIO(), 'rb', **{keyword: 'x'})
    except ValueError as err:
        print(str(err))
for payload in (b'invalid', b'BZh1', bz2.compress(b'hi')[:-1], bz2.compress(b'hi') + b'bad'):
    try:
        with bz2.BZ2File(BytesIO(payload)) as f:
            print(f.read())
    except (EOFError, OSError) as err:
        print(type(err).__name__, str(err))
