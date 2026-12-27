# Covers: stdlib.zipfile
# Reads: stdlib.zipfile.ZipFile.comment stdlib.zipfile.ZipInfo.CRC stdlib.zipfile.ZipInfo.comment stdlib.zipfile.ZipInfo.compress_level stdlib.zipfile.ZipInfo.compress_size stdlib.zipfile.ZipInfo.compress_type stdlib.zipfile.ZipInfo.create_system stdlib.zipfile.ZipInfo.create_version stdlib.zipfile.ZipInfo.date_time stdlib.zipfile.ZipInfo.external_attr stdlib.zipfile.ZipInfo.extra stdlib.zipfile.ZipInfo.extract_version stdlib.zipfile.ZipInfo.file_size stdlib.zipfile.ZipInfo.filename stdlib.zipfile.ZipInfo.flag_bits stdlib.zipfile.ZipInfo.header_offset stdlib.zipfile.ZipInfo.internal_attr stdlib.zipfile.ZipInfo.orig_filename stdlib.zipfile.ZipInfo.reserved stdlib.zipfile.ZipInfo.volume
from io import BytesIO
import zipfile

stream = BytesIO()
with zipfile.ZipFile(stream, 'w') as archive:
    entry = zipfile.ZipInfo('café.txt', (2024, 12, 1, 1, 2, 4))
    entry.comment = b'source'
    entry.extra = b'\xfe\xca\x01\x00A'
    entry.external_attr = 0o644 << 16
    archive.comment = b'archive'
    archive.writestr(entry, b'contents')
with zipfile.ZipFile(stream) as archive:
    row = archive.getinfo('café.txt')
    print(archive.comment, row.filename, row.orig_filename, row.date_time, row.comment, row.extra)
    print(row.file_size, row.CRC, row.compress_size, row.compress_type, row.compress_level)
    print(row.create_version, row.extract_version, row.create_system, row.volume, row.reserved)
    print(row.internal_attr, row.external_attr, row.flag_bits, row.header_offset)
