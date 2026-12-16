# Covers: stdlib.linecache
import linecache
from pathlib import Path

for name, data in [('latin.py', b'# coding: latin-1\n# caf\xe9'),
                   ('utf.py', b'\xef\xbb\xbfprint(123)\n'), ('empty.py', b''),
                   ('bad.py', b'# coding: nonexistent\n'), ('raw.py', b'\xff')]:
    Path(name).write_bytes(data)
    print(name, linecache.getlines(name), name in linecache.cache)
