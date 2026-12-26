# Covers: stdlib.genericpath stdlib.os stdlib.pathlib stdlib.genericpath.ALLOW_MISSING stdlib.os.path
# Calls: stdlib.genericpath.exists stdlib.genericpath.getatime stdlib.genericpath.getctime stdlib.genericpath.getmtime stdlib.genericpath.getsize stdlib.genericpath.isdevdrive stdlib.genericpath.isdir stdlib.genericpath.isfile stdlib.genericpath.isjunction stdlib.genericpath.islink stdlib.genericpath.lexists stdlib.genericpath.samefile stdlib.genericpath.sameopenfile stdlib.genericpath.samestat stdlib.os.path.realpath
import genericpath
import os.path
from pathlib import Path

first = Path('first')
second = Path('second')
first.write_bytes(b'foo')
second.write_bytes(b'bar')
for entry in (first, second, '.', 'missing'):
    print(genericpath.exists(entry), genericpath.lexists(entry), genericpath.isdir(entry),
          genericpath.isfile(entry), genericpath.islink(entry), genericpath.isjunction(entry),
          genericpath.isdevdrive(entry))
s = first.stat()
print(genericpath.getsize(first), genericpath.getmtime(first) == s.st_mtime,
      genericpath.getatime(first) == s.st_atime, genericpath.getctime(first) == s.st_ctime)
print(genericpath.samefile(first, './first'), genericpath.samefile(first, second))
print(genericpath.samestat(s, first.stat()), genericpath.samestat(s, second.stat()))
with first.open('rb') as source, second.open('rb') as other:
    print(genericpath.sameopenfile(source.fileno(), source.fileno()))
    print(genericpath.sameopenfile(source.fileno(), other.fileno()))
print(genericpath.ALLOW_MISSING is os.path.ALLOW_MISSING)
print(os.path.realpath('/not-here/../none', strict=genericpath.ALLOW_MISSING))
try:
    genericpath.getsize('missing')
except FileNotFoundError:
    print('missing')
