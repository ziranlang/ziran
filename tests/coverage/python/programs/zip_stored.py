# Covers: stdlib.zipfile
from io import BytesIO
from zipfile import ZipInfo, ZipFile

stream = BytesIO()
stream.write(b'prefix')
with ZipFile(stream, 'w') as z:
    z.comment = b'test'
    for name, data in [('x', b'123'), ('café', b'\x00\xff')]:
        item = ZipInfo(name, (2000, 12, 31, 23, 59, 58))
        z.writestr(item, data)
print(list(stream.getvalue()))
with ZipFile(stream) as z:
    print([list(z.read(n)) for n in z.namelist()])
    print([i.header_offset for i in z.infolist()])
