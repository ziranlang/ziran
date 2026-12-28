# Covers: stdlib.tarfile.TarInfo.fromtarfile
from io import BytesIO
import tarfile as tar

for fmt in (tar.USTAR_FORMAT, tar.GNU_FORMAT, tar.PAX_FORMAT):
    stream = BytesIO()
    name = 'record' if fmt == tar.USTAR_FORMAT else 'segment/' * 18 + 'record'
    with tar.open(fileobj=stream, mode='w:', format=fmt) as archive:
        item = tar.TarInfo(name)
        item.size = 513
        if fmt == tar.PAX_FORMAT:
            item.pax_headers = {'comment': 'winter', 'uid': '125'}
        archive.addfile(item, BytesIO(b'a' * 512 + b'z'))
        link = tar.TarInfo('alias')
        link.type = tar.SYMTYPE
        link.linkname = name
        archive.addfile(link)
    stream.seek(0)
    with tar.open(fileobj=stream, mode='r:') as archive:
        print(archive.fileobj is stream, archive.fileobj.tell(), archive.offset)
        stream.seek(0)
        for i in range(2):
            header = tar.TarInfo.fromtarfile(archive)
            print(header.name, header.linkname, header.uid, header.size)
            print(header.offset, header.offset_data, stream.tell(), archive.offset)
            print(header.pax_headers.get('comment'), stream.read(3))
            stream.seek(archive.offset)
        for pos in (archive.offset, len(stream.getvalue()) - 2, len(stream.getvalue())):
            stream.seek(pos)
            try:
                tar.TarInfo.fromtarfile(archive)
            except tar.HeaderError as error:
                print(type(error).__name__, str(error), stream.tell())

# Offsets remain relative to the underlying stream, even inside a container.
embedded = BytesIO(b'prefix' + stream.getvalue())
embedded.seek(6)
with tar.open(fileobj=embedded, mode='r:') as archive:
    embedded.seek(6)
    entry = tar.TarInfo.fromtarfile(tarfile=archive)
    print(entry.offset, entry.offset_data, archive.offset, archive.extractfile(entry).read()[-1:])
    # A complete extension followed by a short member header is a distinct error.
    embedded.seek(6)
    embedded.truncate(6 + 1024 + 7)
    try:
        tar.TarInfo.fromtarfile(archive)
    except tar.HeaderError as error:
        print(type(error).__name__, str(error))
