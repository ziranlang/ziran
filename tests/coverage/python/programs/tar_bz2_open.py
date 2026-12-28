# Covers: stdlib.tarfile.TarFile.bz2open
import tarfile
from io import BytesIO

payload = b'binary tar\0\xff' * 200
entry = tarfile.TarInfo('nested/é.txt')
entry.size = len(payload)
with tarfile.TarFile.bz2open('test.tar.bz2', 'w') as dst:
    dst.addfile(entry, BytesIO(payload))
for mode in ('r', 'r:*', 'r:bz2'):
    with tarfile.open('test.tar.bz2', mode) as src:
        print(src.getnames(), src.extractfile(entry.name).read() == payload)
with tarfile.TarFile.bz2open('test.tar.bz2', 'r') as src:
    print(src.extractfile(entry.name).read() == payload)
