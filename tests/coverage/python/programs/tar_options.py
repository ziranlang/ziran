# Covers: stdlib.tarfile.TarFile.taropen stdlib.tarfile.TarFile.gzopen stdlib.tarfile.TarFile.dereference stdlib.tarfile.TarFile.encoding stdlib.tarfile.TarFile.errors stdlib.tarfile.TarFile.format stdlib.tarfile.TarFile.debug stdlib.tarfile.TarFile.errorlevel stdlib.tarfile.TarFile.ignore_zeros stdlib.tarfile.TarFile.tarinfo
# Reads: stdlib.tarfile.TarInfo.path stdlib.tarfile.TarInfo.linkpath
import tarfile as tar
from io import BytesIO
from pathlib import Path

print(tar.TarFile.dereference, tar.TarFile.format, tar.TarFile.encoding, tar.TarFile.errors)
print(tar.TarFile.debug, tar.TarFile.errorlevel, tar.TarFile.ignore_zeros)
print(tar.TarFile.tarinfo('record').name)

Path('source').write_bytes(b'data')
for create in (tar.TarFile.taropen, tar.TarFile.gzopen):
    stream = BytesIO()
    with create(None, mode='w', fileobj=stream, dereference=True, format=tar.GNU_FORMAT, debug=1, errorlevel=2) as output:
        print(output.dereference, output.format, output.encoding, output.errors)
        print(output.debug, output.errorlevel, output.ignore_zeros, output.tarinfo is tar.TarInfo)
        member = output.gettarinfo('source', 'folder/data')
        print(member.path, member.linkpath, member.size, member.isfile())
        member.path = 'renamed'
        member.linkpath = 'target'
        print(member.name, member.linkname)
        output.addfile(member, BytesIO(b'data'))
    stream.seek(0)
    with create(None, 'r', stream) as archive:
        print(archive.getnames(), archive.extractfile('renamed').read())
        print(archive.format, archive.debug, archive.errorlevel, archive.dereference)
    print(stream.closed)
    try:
        create(None, 'bad', stream)
    except ValueError as error:
        print(str(error))

stream = BytesIO()
for part in ('first', 'second'):
    with tar.TarFile.taropen(None, 'w', stream) as output:
        output.addfile(tar.TarInfo(part))
for ignore in (False, True):
    stream.seek(0)
    with tar.TarFile.taropen(None, 'r', stream, ignore_zeros=ignore) as archive:
        print(archive.ignore_zeros, archive.getnames())
