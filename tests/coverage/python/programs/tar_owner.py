# Covers: stdlib.tarfile.TarInfo
# Reads: stdlib.tarfile.TarInfo.tarfile
from io import BytesIO
from pathlib import Path
import tarfile as tar
import warnings

Path('payload').write_bytes(b'abc')
with warnings.catch_warnings(record=True) as log:
    warnings.simplefilter('always')
    item = tar.TarInfo('file')
    try:
        print(item.tarfile)
    except AttributeError as error:
        print(type(error).__name__, str(error))
    with tar.open(fileobj=BytesIO(), mode='w:') as archive:
        item.tarfile = archive
        print(item.tarfile is archive)
        disk = archive.gettarinfo('payload')
        print(disk.tarfile is archive, disk.replace(deep=False).tarfile is archive)
        disk.tarfile = None
        print(disk.tarfile is None)
    print(len(log), log[0].category.__name__, str(log[0].message))
