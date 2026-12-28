# Covers: stdlib.tarfile
import tarfile

with tarfile.open('test.tar.bz2', 'w:bz2') as out:
    out.addfile(tarfile.TarInfo('empty'))
with tarfile.open('test.tar.bz2', 'r:bz2') as src:
    print(src.getnames())
