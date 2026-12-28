# Covers: stdlib.tarfile.TarInfo stdlib.tarfile.open
# Calls: stdlib.tarfile.TarFile.makedir stdlib.tarfile.TarFile.makefile stdlib.tarfile.TarFile.makeunknown stdlib.tarfile.TarFile.chmod stdlib.tarfile.TarFile.utime
import io
import tarfile
from pathlib import Path

buf = io.BytesIO()
with tarfile.open(fileobj=buf, mode='w:gz') as writer:
    directory = tarfile.TarInfo('notes')
    directory.type = tarfile.DIRTYPE
    directory.mode = 0o751
    writer.addfile(directory)
    for name, kind, data in [
        ('notes/data', tarfile.REGTYPE, b'\x00\xffend'),
        ('other', b'Z', b'unknown'),
        ('empty', tarfile.REGTYPE, b''),
    ]:
        entry = tarfile.TarInfo(name)
        entry.type = kind
        entry.size = len(data)
        entry.mode = 0o640
        entry.mtime = 123456789
        writer.addfile(entry, io.BytesIO(data))

buf.seek(0)
with tarfile.open(fileobj=buf) as archive:
    folder, data, other, empty = archive.getmembers()
    root = Path('out')
    print(archive.makedir(folder, root), archive.makedir(folder, root), root.is_dir())
    path = root / 'saved'
    print(archive.makefile(tarinfo=data, targetpath=path), path.read_bytes())
    print(archive.chmod(data, path), path.stat().st_mode & 0o777)
    print(archive.utime(data, path), int(path.stat().st_mtime))
    print(archive.makeunknown(other, path), path.read_bytes())
    print(archive.makefile(empty, path), path.stat().st_size)
    try:
        archive.makedir(folder, path)
    except FileExistsError as exc:
        print(type(exc).__name__)
    for method in [archive.chmod, archive.utime]:
        print(method(data.replace(mode=None, mtime=None), 'absent'))
        try:
            method(data, 'absent')
        except tarfile.ExtractError as exc:
            print(type(exc).__name__, str(exc), type(exc.__cause__).__name__)
    sparse = data.replace()
    sparse.size = 14
    sparse.sparse = [(1, 2), (9, 3)]
    print(archive.makefile(sparse, path), path.read_bytes())
    short = data.replace()
    short.offset_data = 1024 * 1024
    try:
        archive.makefile(short, path)
    except tarfile.ReadError as exc:
        print(type(exc).__name__, str(exc))
