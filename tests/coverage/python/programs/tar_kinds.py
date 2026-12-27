# Covers: stdlib.tarfile.TarFile.open
# Calls: stdlib.tarfile.TarFile stdlib.tarfile.TarFile.close stdlib.tarfile.TarInfo.get_info stdlib.tarfile.TarInfo.isblk stdlib.tarfile.TarInfo.ischr stdlib.tarfile.TarInfo.isfifo stdlib.tarfile.TarInfo.issparse
import tarfile as tar
from io import BytesIO

stream = BytesIO()
archive = tar.TarFile(fileobj=stream, mode='w')
for index, kind in enumerate((tar.BLKTYPE, tar.CHRTYPE, tar.FIFOTYPE, tar.DIRTYPE, tar.REGTYPE)):
    item = tar.TarInfo('item' + str(index))
    item.type = kind
    print(item.get_info()['name'], item.isblk(), item.ischr(), item.isfifo(), item.issparse())
    archive.addfile(item)
print(archive.close(), stream.closed)
stream.seek(0)
with tar.TarFile.open(fileobj=stream) as reader:
    print(reader.getnames())
