# Covers: stdlib.os stdlib.posixpath stdlib.pathlib stdlib.os.path
# Calls: stdlib.io.BufferedReader.fileno stdlib.os.path.exists stdlib.os.path.getatime stdlib.os.path.getctime stdlib.os.path.getmtime stdlib.os.path.getsize stdlib.os.path.isdevdrive stdlib.os.path.isdir stdlib.os.path.isfile stdlib.os.path.isjunction stdlib.os.path.islink stdlib.os.path.ismount stdlib.os.path.lexists stdlib.os.path.samefile stdlib.os.path.sameopenfile stdlib.os.path.samestat stdlib.pathlib.Path stdlib.pathlib.PosixPath.stat stdlib.pathlib.PosixPath.write_bytes stdlib.posixpath.exists stdlib.posixpath.getatime stdlib.posixpath.getctime stdlib.posixpath.getmtime stdlib.posixpath.getsize stdlib.posixpath.isdevdrive stdlib.posixpath.isdir stdlib.posixpath.isfile stdlib.posixpath.isjunction stdlib.posixpath.islink stdlib.posixpath.ismount stdlib.posixpath.lexists stdlib.posixpath.samefile stdlib.posixpath.sameopenfile stdlib.posixpath.samestat
import os.path
import posixpath
from pathlib import Path

p = Path('data.bin')
p.write_bytes(b'abc\x00')
s = p.stat()
for name in ('data.bin', 'missing', '.'):
    print(os.path.exists(name), os.path.lexists(name), os.path.isfile(name), os.path.isdir(name),
          os.path.islink(name), os.path.isjunction(name), os.path.isdevdrive(name))
    print(posixpath.exists(name), posixpath.lexists(name), posixpath.isfile(name), posixpath.isdir(name),
          posixpath.islink(name), posixpath.isjunction(name), posixpath.isdevdrive(name))
print(os.path.ismount('data.bin'), posixpath.ismount('missing'))
print(os.path.getsize(p), posixpath.getsize('data.bin'))
print(os.path.getmtime(p) == s.st_mtime, os.path.getatime(p) == s.st_atime, os.path.getctime(p) == s.st_ctime)
print(posixpath.getmtime(p) == s.st_mtime, posixpath.getatime(p) == s.st_atime, posixpath.getctime(p) == s.st_ctime)
print(os.path.samefile('data.bin', './data.bin'), os.path.samestat(s, p.stat()))
print(posixpath.samefile('data.bin', './data.bin'), posixpath.samestat(s, p.stat()))
with open('data.bin', 'rb') as f:
    print(os.path.sameopenfile(f.fileno(), f.fileno()), posixpath.sameopenfile(f.fileno(), f.fileno()))
try:
    os.path.getsize('missing')
except FileNotFoundError:
    print('absent')
