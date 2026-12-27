# Covers: stdlib.zipfile
# Calls: stdlib.zipfile.ZipInfo.FileHeader stdlib.zipfile.ZipFile.printdir
import zipfile
from io import BytesIO, StringIO

stream = BytesIO()
with zipfile.ZipFile(stream, 'w') as z:
    for key in ('docs/', 'plain', 'café.txt', 'π/文', 'a' * 55):
        info = zipfile.ZipInfo(key, (2024, 2, 29, 18, 17, 13))
        info.extra = b'\xfe\xca\x02\x00ok'
        info.comment = b'ignored locally'
        z.writestr(info, b'' if key.endswith('/') else b'hello')
        header = info.FileHeader()
        start = info.header_offset
        print(key, header.hex(), stream.getvalue()[start:start + len(header)] == header)
    out = StringIO()
    print(z.printdir(file=out))
    print(repr(out.getvalue()))
with zipfile.ZipFile(stream) as z:
    print(z.printdir())
    for item in z.infolist():
        print(item.FileHeader(zip64=True).hex(), item.extract_version, item.create_version)

for kind in (zipfile.ZIP_STORED, zipfile.ZIP_DEFLATED, zipfile.ZIP_BZIP2, zipfile.ZIP_LZMA):
    info = zipfile.ZipInfo('name')
    info.compress_type = kind
    info.flag_bits = 8
    info.compress_size = 57
    info.file_size = 2**32 + 1
    print(info.FileHeader().hex(), info.create_version, info.extract_version)
    info.flag_bits = 0
    info.CRC = 0x12345678
    print(info.FileHeader().hex(), info.create_version, info.extract_version)
