# Covers: stdlib.tarfile stdlib.io
# Calls: stdlib.tarfile.TarInfo.isdev stdlib.tarfile.TarInfo.islnk stdlib.tarfile.TarInfo.issym
import tarfile
from io import BytesIO

for fmt in [tarfile.GNU_FORMAT, tarfile.PAX_FORMAT]:
    stream = BytesIO()
    with tarfile.open(fileobj=stream, mode='w', format=fmt) as f:
        for name, kind, link in [('folder/data', tarfile.REGTYPE, ''), ('symbol', tarfile.SYMTYPE, 'folder/data'), ('hard', tarfile.LNKTYPE, 'folder/data'), ('a'*108, tarfile.REGTYPE, '')]:
            t = tarfile.TarInfo(name)
            t.type = kind
            t.linkname = link
            if t.isfile():
                t.size = 4
            f.addfile(t, BytesIO(b'text'))
    print(len(stream.getvalue()))
    stream.seek(0)
    with tarfile.open(fileobj=stream) as f:
        print(f.getnames())
        for t in f:
            print(t.islnk(), t.issym(), t.isdev(), t.isfile(), t.linkname, t.offset, t.offset_data, f.extractfile(t).read())
