# Covers: stdlib.tarfile stdlib.io
# Calls: stdlib.io.BytesIO stdlib.io.BytesIO.seek stdlib.io.BytesIO.tell stdlib.tarfile.TarFile.addfile stdlib.tarfile.TarFile.extractfile stdlib.tarfile.TarFile.getmember stdlib.tarfile.TarFile.getnames stdlib.tarfile.TarInfo stdlib.tarfile.TarInfo.isdir stdlib.tarfile.TarInfo.isfile stdlib.tarfile.TarInfo.isreg stdlib.tarfile.is_tarfile stdlib.tarfile.open
import tarfile
from io import BytesIO

for mode in ['w', 'w:gz']:
    stream = BytesIO()
    with tarfile.open(fileobj=stream, mode=mode) as archive:
        d = tarfile.TarInfo('docs')
        d.type = tarfile.DIRTYPE
        archive.addfile(d)
        for name, data in [('docs/a.txt', b'hi\n'), ('docs/α.txt', b'\0\xff'), ('long/' + 'n'*121, b'last'), ('empty', b'')]:
            t = tarfile.TarInfo(name)
            t.uid, t.gid, t.mtime = 1000, 2, 123456
            t.uname, t.gname = 'user', 'group'
            t.size = len(data)
            archive.addfile(t, BytesIO(data))
    print(stream.closed)
    stream.seek(0)
    print(tarfile.is_tarfile(stream), stream.tell())
    with tarfile.open(fileobj=stream) as f:
        print(f.getnames())
        for m in f:
            print(m.name, m.size, m.uid, m.gid, m.mode, m.uname, m.gname, m.mtime, m.offset, m.offset_data, m.isdir(), m.isreg(), m.type)
            if m.isfile():
                print(list(f.extractfile(m).read()))
        print(f.extractfile('docs'), f.getmember('docs/α.txt').pax_headers)
