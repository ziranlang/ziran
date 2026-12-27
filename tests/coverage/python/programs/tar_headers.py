# Covers: stdlib.tarfile stdlib.tarfile.GNU_FORMAT stdlib.tarfile.HeaderError stdlib.tarfile.PAX_FORMAT stdlib.tarfile.TarInfo.frombuf stdlib.tarfile.USTAR_FORMAT
# Calls: stdlib.tarfile.TarInfo.tobuf
import tarfile as tar

for fmt in [tar.USTAR_FORMAT, tar.GNU_FORMAT, tar.PAX_FORMAT]:
    h = tar.TarInfo('first/test.txt')
    h.size, h.uid, h.gid, h.mtime, h.mode = 1027, 10, 21, 123456789, 0o601
    h.uname, h.gname = 'user', 'grp'
    data = h.tobuf(fmt)
    print(len(data), list(data[:18]), list(data[100:157]), list(data[257:269]), sum(data))
    y = tar.TarInfo.frombuf(data, 'utf-8', 'strict')
    print(y.name, y.size, y.uid, y.gid, y.uname, y.gname, y.mtime, y.mode, y.chksum)
    y = h.replace(name='next', uid=7, mtime=12)
    print(y.name, h.name, y.uid, h.uid, y.mtime, h.mtime)
for data in [b'', b'abc', bytes(512), b'$'*512]:
    try:
        tar.TarInfo.frombuf(data, 'utf-8', 'strict')
    except tar.HeaderError as e:
        print(type(e).__name__, str(e))
