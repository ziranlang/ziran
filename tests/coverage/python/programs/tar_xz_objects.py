# Covers: stdlib.tarfile.TarFile.xzopen stdlib.tarfile
from io import BytesIO
import tarfile

out = BytesIO()
data = b'archive\0\xff' * 27
with tarfile.TarFile.xzopen(None, 'w', out, preset=2) as archive:
    entry = tarfile.TarInfo('dir/é')
    entry.size = len(data)
    archive.addfile(entry, BytesIO(data))
print(out.closed, out.getvalue()[:4])
for mode in ('r', 'r:*', 'r:xz'):
    inp = BytesIO(out.getvalue())
    with tarfile.open(fileobj=inp, mode=mode) as archive:
        print(archive.getnames(), archive.extractfile('dir/é').read() == data)
    print(inp.closed)
for mode in ('a', 'a:xz', 'rw'):
    try:
        tarfile.TarFile.xzopen(None, mode, out)
    except ValueError as exc:
        print(type(exc).__name__, str(exc))
for bad in (b'no', b"\xfd7zXZ\0", b"BZh9"):
    try:
        tarfile.open(mode='r:xz', fileobj=BytesIO(bad))
    except tarfile.ReadError as exc:
        print(str(exc))
