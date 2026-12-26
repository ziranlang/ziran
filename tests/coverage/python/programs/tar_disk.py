# Covers: stdlib.tarfile stdlib.pathlib
# Calls: stdlib.tarfile.TarFile.add stdlib.tarfile.TarFile.getmembers stdlib.tarfile.TarInfo.replace
import tarfile
from pathlib import Path

Path('docs').mkdir()
Path('docs/a').write_bytes(b'\xff\x00')
Path('docs/b').write_text('hello\n')
Path('docs/ignore').write_text('skip')

def select(info):
    if info.name.endswith('ignore'):
        return None
    return info.replace(uid=5, mtime=123456789, deep=False)

with tarfile.open('out.tar', 'w') as storage:
    storage.add('docs', arcname='dir', filter=select)
print(tarfile.is_tarfile('out.tar'), tarfile.is_tarfile('docs/b'))
with tarfile.open('out.tar', 'a') as storage:
    storage.addfile(tarfile.TarInfo('extra'))
with tarfile.open('out.tar') as storage:
    for item in storage.getmembers():
        print(item.name, item.isdir(), item.uid, item.mtime, item.size)
    print(list(storage.extractfile('dir/a').read()), storage.extractfile('dir/b').readline())
    try:
        storage.getmember('missing')
    except KeyError as e:
        print(e.args)
