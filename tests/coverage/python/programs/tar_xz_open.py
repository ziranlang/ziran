# Covers: stdlib.tarfile.TarFile.xzopen
import tarfile
from io import BytesIO

payload = b'binary tar\0\xff' * 200
entry = tarfile.TarInfo('nested/é.txt')
entry.size = len(payload)
with tarfile.TarFile.xzopen('test.tar.xz', 'w') as dst:
    dst.addfile(entry, BytesIO(payload))
for mode in ('r', 'r:*', 'r:xz'):
    with tarfile.open('test.tar.xz', mode) as src:
        print(src.getnames(), src.extractfile(entry.name).read() == payload)
with tarfile.TarFile.xzopen('test.tar.xz', 'r') as src:
    print(src.extractfile(entry.name).read() == payload)
