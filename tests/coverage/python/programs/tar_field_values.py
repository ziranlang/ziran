# Covers: stdlib.tarfile.DEFAULT_FORMAT stdlib.tarfile.ENCODING
# Reads: stdlib.tarfile.TarInfo.chksum stdlib.tarfile.TarInfo.devmajor stdlib.tarfile.TarInfo.devminor stdlib.tarfile.TarInfo.gid stdlib.tarfile.TarInfo.gname stdlib.tarfile.TarInfo.linkname stdlib.tarfile.TarInfo.mode stdlib.tarfile.TarInfo.mtime stdlib.tarfile.TarInfo.name stdlib.tarfile.TarInfo.offset stdlib.tarfile.TarInfo.offset_data stdlib.tarfile.TarInfo.pax_headers stdlib.tarfile.TarInfo.size stdlib.tarfile.TarInfo.sparse stdlib.tarfile.TarInfo.type stdlib.tarfile.TarInfo.uid stdlib.tarfile.TarInfo.uname
import tarfile as tar
from io import BytesIO

stream = BytesIO()
with tar.open(fileobj=stream, mode='w', format=tar.DEFAULT_FORMAT, encoding=tar.ENCODING) as output:
    member = tar.TarInfo('records/data')
    member.size, member.mode, member.mtime = 3, 0o640, 17112233
    member.uid, member.gid = 501, 20
    member.uname, member.gname = 'writer', 'staff'
    output.addfile(member, BytesIO(b'abc'))
    link = tar.TarInfo('latest')
    link.type, link.linkname = tar.SYMTYPE, member.name
    output.addfile(link)
stream.seek(0)
with tar.open(fileobj=stream) as archive:
    for item in archive:
        print(item.name, item.size, item.type, item.linkname, item.mode, item.mtime)
        print(item.uid, item.uname, item.gid, item.gname, item.chksum)
        print(item.devmajor, item.devminor, item.offset, item.offset_data, item.pax_headers, item.sparse)
