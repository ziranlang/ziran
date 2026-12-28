# Covers: stdlib.tarfile stdlib.bz2 stdlib.lzma
import tarfile
import bz2
import lzma
from io import BytesIO


def make():
    out = BytesIO()
    data = b'archive\0\xff' * 27
    with tarfile.open(fileobj=out, mode='w:', format=tarfile.USTAR_FORMAT) as archive:
        entry = tarfile.TarInfo('dir/file')
        entry.size = len(data)
        archive.addfile(entry, BytesIO(data))
    return out.getvalue()


def inspect_archive(raw):
    with tarfile.open(fileobj=BytesIO(raw), mode='r:') as src:
        print(src.getnames(), src.extractfile('dir/file').read() == b'archive\0\xff' * 27)


def run():
    raw = make()
    print(len(raw))
    for level in (1, 2, 9):
        packed = bz2.compress(raw, level)
        print(packed[:4])
        inspect_archive(bz2.decompress(packed))
    for preset in (0, 3, 7):
        packed = lzma.compress(raw, preset=preset)
        print(packed[:4])
        inspect_archive(lzma.decompress(packed))


if __name__ == '__main__':
    run()
