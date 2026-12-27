# Covers: stdlib.tarfile.tar_filter stdlib.tarfile.data_filter stdlib.tarfile.fully_trusted_filter
import os
import tarfile as tar
from pathlib import Path

root = Path('target')
root.mkdir()
os.symlink('../sibling', 'target/out')
for name, kind, link in (
    ('/docs/file', tar.REGTYPE, ''), ('folder', tar.DIRTYPE, ''),
    ('../target2/file', tar.REGTYPE, ''), ('out/child', tar.REGTYPE, ''),
    ('data', tar.FIFOTYPE, ''), ('link', tar.SYMTYPE, '/absolute'),
    ('d/a', tar.SYMTYPE, '../data'), ('d/a', tar.LNKTYPE, '../data'),
    ('d/a//', tar.SYMTYPE, '../../outside'), ('d/a', tar.LNKTYPE, 'folder/../data'),
    ('d/a', tar.SYMTYPE, '../out/child'), ('.', tar.SYMTYPE, 'sub'),
):
    item = tar.TarInfo(name)
    item.type, item.linkname = kind, link
    item.mode, item.uid, item.uname = 0o7677, 17, 'owner'
    print(tar.fully_trusted_filter(item, root) is item)
    for select in (tar.tar_filter, tar.data_filter):
        try:
            result = select(item, root)
            print(result.name, result.mode, result.linkname, result.uid, result.uname,
                  result.gid, result.gname, result.pax_headers is item.pax_headers)
            print(select(result, root) is result)
        except tar.FilterError as exc:
            print(type(exc).__name__, exc.tarinfo is item, isinstance(exc, tar.TarError))
    print(item.name, item.linkname, item.mode, item.uid, item.uname)
