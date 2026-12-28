# Covers: stdlib.shutil
# Calls: stdlib.shutil.make_archive
import os
from pathlib import Path
import shutil
import tarfile

Path('src/tree').mkdir(parents=True)
Path('src/tree/payload').write_bytes(b'content')
for fmt in ('tar', 'gztar', 'bztar', 'xztar'):
    name = shutil.make_archive('bundle', fmt, 'src', 'tree', owner='root', group='root')
    with tarfile.open(name) as archive:
        for item in archive:
            print(item.name, item.uid, item.gid, item.uname, item.gname)
        print(archive.extractfile('tree/payload').read())
source = os.stat('src/tree/payload')
name = shutil.make_archive('missing', 'tar', 'src', 'tree',
                           owner='unknown-archive-user-419', group='unknown-archive-group-419')
with tarfile.open(name) as archive:
    entry = archive.getmember('tree/payload')
    print(entry.uid == source.st_uid, entry.gid == source.st_gid)
for args in ({'owner': 17}, {'group': 9}, {'group': b'root'}, {'owner': 'bad\x00owner'}):
    try:
        shutil.make_archive('preview', 'tar', 'src', 'tree', dry_run=True, **args)
    except (TypeError, ValueError) as exc:
        print(type(exc).__name__, str(exc))
