# Covers: stdlib.tarfile.TarFile.fileobject stdlib.tarfile.open
# Calls: stdlib.tarfile.TarFile.extractfile
from io import BytesIO, BufferedReader, UnsupportedOperation
import tarfile

buf = BytesIO()
with tarfile.open(fileobj=buf, mode='w:gz') as writer:
    for name, data in [('a', b'one\ntwo\n'), ('b', b'\xff!\x00')]:
        item = tarfile.TarInfo(name)
        item.size = len(data)
        writer.addfile(item, BytesIO(data))

buf.seek(0)
with tarfile.open(fileobj=buf) as archive:
    a, b = archive.getmembers()
    with tarfile.TarFile.fileobject(archive, a) as first, archive.extractfile('b') as second:
        print(isinstance(first, BufferedReader), type(second).__name__, first.mode, second.name)
        print(first.readable(), first.writable(), first.seekable(), first.closed)
        print(first.readline(), first.tell(), second.read(1), second.tell())
        print(first.seek(-3, 2), first.read(), second.seek(0), second.read())
        print(first.seek(100), first.read(), first.seek(0))
        dest = bytearray(4)
        print(first.readinto(dest), bytes(dest), first.read())
        try:
            second.write(b'more')
        except UnsupportedOperation as exc:
            print(type(exc).__name__, str(exc))
    print(first.closed, second.closed, archive.closed)
    sparse = b.replace()
    sparse.size = 9
    sparse.sparse = [(1, 1), (6, 2)]
    with archive.extractfile(sparse) as view:
        print(view.read(), view.seek(4), view.read(3))
    truncated = b.replace()
    truncated.offset_data = 999999
    try:
        archive.extractfile(truncated).read()
    except tarfile.ReadError as exc:
        print(str(exc))
