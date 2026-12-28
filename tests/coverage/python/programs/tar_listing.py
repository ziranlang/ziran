# Covers: stdlib.tarfile.open
# Calls: stdlib.tarfile.TarFile.list
from io import BytesIO
import tarfile as tar
import time

stream = BytesIO()
with tar.open(fileobj=stream, mode='w:') as archive:
    for name, kind in [('dir', tar.DIRTYPE), ('dir/data', tar.REGTYPE),
                       ('alias', tar.SYMTYPE), ('hard', tar.LNKTYPE),
                       ('pipe', tar.FIFOTYPE), ('drive', tar.BLKTYPE),
                       ('tty', tar.CHRTYPE)]:
        item = tar.TarInfo(name)
        item.type = kind
        item.mode = 0o1755
        item.mtime = int(time.mktime((2024, 3, 20, 12, 34, 56, 0, 0, -1)))
        item.uid, item.gid = 31, 45
        if item.isdev():
            item.devmajor, item.devminor = 7, 12
        if item.islnk() or item.issym():
            item.linkname = 'dir/data'
        if item.isreg():
            item.uname, item.gname, item.size = 'user', 'staff', 4
        archive.addfile(item, BytesIO(b'test'))
stream.seek(0)
with tar.open(fileobj=stream) as archive:
    print(archive.list())
    entries = archive.getmembers()
    archive.list(False, members=[entries[2], entries[0]])
    archive.list(members=[entries[1].replace(mode=None, mtime=None)])
try:
    archive.list()
except OSError as error:
    print(str(error))
