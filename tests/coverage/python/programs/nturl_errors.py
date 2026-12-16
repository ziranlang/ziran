# Covers: stdlib.nturl2path
from nturl2path import *

for url in ['C:bad:path', '1:/dir', '|missing', '///1|bad', 'C:/A|B', '//localhost/path']:
    try:
        print(repr(url2pathname(url=url)))
    except (OSError, IndexError) as exc:
        print(type(exc).__name__, str(exc))
for path in ['//?/foo', 'x:y:z', 'ab:cd', ':no-drive', '//?/UNC/server/a', 'a:\\dir']:
    try:
        print(pathname2url(p=path))
    except OSError as exc:
        print(type(exc).__name__, str(exc))
for value in [b'raw', None, 12, ['a']]:
    for convert in [pathname2url, url2pathname]:
        try:
            print(convert(value))
        except (TypeError, AttributeError) as exc:
            print(type(exc).__name__, str(exc))
