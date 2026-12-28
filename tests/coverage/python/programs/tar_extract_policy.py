# Covers: stdlib.tarfile.TarFile.extraction_filter stdlib.tarfile.data_filter
# Calls: stdlib.tarfile.TarFile.extract stdlib.tarfile.TarFile.extractall
from io import BytesIO
from pathlib import Path
import tarfile
import warnings

buf = BytesIO()
with tarfile.open(fileobj=buf, mode='w:') as writer:
    for name in ('../escape', '/safe', 'jump/file', 'pipe', 'ok'):
        member = tarfile.TarInfo(name)
        if name == 'pipe':
            member.type = tarfile.FIFOTYPE
        writer.addfile(member)

buf.seek(0)
root = Path('out')
root.mkdir()
Path('elsewhere').mkdir()
(root / 'jump').symlink_to('../elsewhere')
print(tarfile.TarFile.extraction_filter)
with tarfile.open(fileobj=buf) as archive:
    with warnings.catch_warnings(record=True) as seen:
        warnings.simplefilter('always')
        print(archive.extract('ok', root))
        print(len(seen), seen[0].category.__name__, str(seen[0].message))
    archive.extraction_filter = 'data'
    try:
        archive.extract('ok', root)
    except TypeError as exc:
        print(str(exc))
    archive.extraction_filter = tarfile.data_filter
    for name in ('../escape', 'jump/file', 'pipe'):
        try:
            archive.extract(name, root)
        except tarfile.FilterError as exc:
            print(type(exc).__name__, exc.tarinfo.name)
    for key in ('unknown', '__proto__'):
        try:
            archive.extractall(root, filter=key)
        except ValueError as exc:
            print(str(exc))
    archive.errorlevel = 0
    print(archive.extractall(root))
    print((root / 'safe').is_file(), Path('escape').exists(), Path('elsewhere/file').exists(), (root / 'pipe').exists())

    def reject(member, path):
        raise tarfile.ExtractError('blocked')

    for level in (1, 2):
        archive.errorlevel = level
        try:
            print(archive.extract('ok', root, filter=reject))
        except tarfile.ExtractError as exc:
            print(type(exc).__name__, str(exc))
