# Covers: stdlib.tarfile.TarFile.open stdlib.tarfile.TarFile.taropen
# Calls: stdlib.tarfile.TarFile.gettarinfo
import os
from io import BytesIO
from pathlib import Path
import tarfile as tar

Path('files').mkdir()
Path('files/data').write_bytes(b'buffers')
os.link('files/data', 'files/hard')
os.symlink('data', 'files/soft')
for follow in (False, True):
    stream = BytesIO()
    with tar.TarFile.taropen(None, 'w', stream, dereference=follow) as archive:
        for name in ('files', 'files/data', 'files/hard', 'files/soft'):
            item = archive.gettarinfo(name, arcname='/root/' + name)
            print(item.name, item.type, item.size, item.linkname)
            archive.add(name, arcname='/root/' + name, recursive=False)
    stream.seek(0)
    with tar.TarFile.open(fileobj=stream) as archive:
        for member in archive:
            if not member.isdir():
                print(member.name, member.type, archive.extractfile(member).read())
with open('files/data', 'rb') as source:
    os.unlink('files/data')
    with tar.open(fileobj=BytesIO(), mode='w') as archive:
        item = archive.gettarinfo(fileobj=source, arcname='still-open')
        print(item.name, item.type, item.size)
