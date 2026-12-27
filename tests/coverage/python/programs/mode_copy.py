# Covers: stdlib.shutil stdlib.zipfile.ZipInfo.from_file stdlib.zipfile.ZIP_BZIP2 stdlib.zipfile.ZIP_LZMA
# Calls: stdlib.shutil.copymode stdlib.zipfile.ZipFile.close
import shutil
import zipfile
from pathlib import Path

source = Path('source')
target = Path('target')
source.write_bytes(b'abc')
target.write_bytes(b'different')
source.chmod(0o751)
target.chmod(0o600)
print(shutil.copymode(source, target), target.stat().st_mode & 0o777)
info = zipfile.ZipInfo.from_file(target, 'package/item.bin')
print(info.filename, info.file_size, info.external_attr >> 16 & 0o777)
print(zipfile.ZIP_BZIP2, zipfile.ZIP_LZMA, zipfile.ZIP_BZIP2 != zipfile.ZIP_LZMA)
archive = zipfile.ZipFile('items.zip', 'w')
archive.writestr(info, target.read_bytes())
print(archive.close())
with zipfile.ZipFile('items.zip') as check:
    print(check.read(info.filename))
