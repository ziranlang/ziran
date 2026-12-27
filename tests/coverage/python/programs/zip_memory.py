# Covers: stdlib.zipfile stdlib.io stdlib.zipfile.ZIP_DEFLATED stdlib.zipfile.ZIP_STORED
# Calls: stdlib.zipfile.ZipFile stdlib.zipfile.ZipFile.getinfo stdlib.zipfile.ZipFile.infolist stdlib.zipfile.ZipFile.mkdir stdlib.zipfile.ZipFile.namelist stdlib.zipfile.ZipFile.open stdlib.zipfile.ZipFile.read stdlib.zipfile.ZipFile.testzip stdlib.zipfile.ZipFile.writestr stdlib.zipfile.ZipInfo stdlib.zipfile.ZipInfo.is_dir stdlib.zipfile.is_zipfile
from zipfile import ZipFile, ZipInfo, ZIP_STORED, ZIP_DEFLATED, is_zipfile
from io import BytesIO

for kind in [ZIP_STORED, ZIP_DEFLATED]:
    data = BytesIO()
    info = ZipInfo('a/test.txt', (2024, 2, 29, 10, 11, 13))
    info.comment = b'hello'
    info.extra = b'\xfe\xca\x01\x00A'
    info.compress_type = kind
    with ZipFile(data, 'w', compression=kind) as z:
        z.comment = b'archive'
        z.mkdir('a')
        z.writestr(info, 'hello ä')
        z.writestr('a/🐍.bin', bytes(range(10)))
        z.writestr('empty', b'')
        print(z.namelist(), list(z.read('a/test.txt')))
        print([x.is_dir() for x in z.infolist()])
    print(data.closed, is_zipfile(data), is_zipfile(BytesIO(b'no')))
    with ZipFile(data) as z:
        print(z.namelist(), z.comment, z.testzip())
        for item in z.infolist():
            print(item.filename, item.compress_type, item.flag_bits, item.file_size, item.CRC, list(z.read(item)))
        x = z.getinfo('a/test.txt')
        print(x.date_time, x.comment, x.extra, x.header_offset)
        with z.open(x) as entry:
            print(entry.name, entry.mode, list(entry.read(2)), entry.tell(), list(entry.read()))
