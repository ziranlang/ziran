# Covers: stdlib.tarfile.TarFile.bz2open stdlib.tarfile
from io import BytesIO
import tarfile

out = BytesIO()
data = b'archive\0\xff' * 27
with tarfile.TarFile.bz2open(None, 'w', out, compresslevel=2) as archive:
    entry = tarfile.TarInfo('dir/é')
    entry.size = len(data)
    archive.addfile(entry, BytesIO(data))
print(out.closed, out.getvalue()[:4])
for mode in ('r', 'r:*', 'r:bz2'):
    inp = BytesIO(out.getvalue())
    with tarfile.open(fileobj=inp, mode=mode) as archive:
        print(archive.getnames(), archive.extractfile('dir/é').read() == data)
    print(inp.closed)
for mode in ('a', 'a:bz2', 'rw'):
    try:
        tarfile.TarFile.bz2open(None, mode, out)
    except ValueError as exc:
        print(type(exc).__name__, str(exc))
for bad in (b'no', b'BZh9', b'BZh0!'):
    try:
        tarfile.open(mode='r:bz2', fileobj=BytesIO(bad))
    except tarfile.ReadError as exc:
        print(str(exc))
