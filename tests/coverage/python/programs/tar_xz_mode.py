# Covers: stdlib.tarfile
import tarfile

with tarfile.open('test.tar.xz', 'w:xz') as out:
    out.addfile(tarfile.TarInfo('empty'))
with tarfile.open('test.tar.xz', 'r:xz') as src:
    print(src.getnames())
