# Covers: stdlib.shutil
# Calls: stdlib.shutil.make_archive stdlib.shutil.unpack_archive
from pathlib import Path
import os
import shutil
import tarfile
import warnings

Path('tree').mkdir()
Path('tree/file').write_bytes(b'contents')
name = shutil.make_archive('sample', 'tar', base_dir='tree')
with warnings.catch_warnings(record=True) as seen:
    shutil.unpack_archive(name, 'normal')
    print('normal', len(seen))
    warnings.simplefilter('always', DeprecationWarning)
    for mode in (None, 'data', 'tar', 'fully_trusted'):
        shutil.unpack_archive(name, 'options', filter=mode)
    print('always', len(seen))
    for item in seen:
        print(item.category.__name__, str(item.message), os.path.basename(item.filename), item.lineno > 0)
    warnings.filterwarnings('error', category=DeprecationWarning, module='^shutil$')
    try:
        shutil.unpack_archive(name, 'blocked')
    except DeprecationWarning as exc:
        print(type(exc).__name__, Path('blocked/tree/file').exists())
    old = tarfile.TarFile.extraction_filter
    try:
        tarfile.TarFile.extraction_filter = staticmethod(tarfile.data_filter)
        shutil.unpack_archive(name, 'configured')
        print('configured', len(seen), Path('configured/tree/file').read_bytes())
    finally:
        tarfile.TarFile.extraction_filter = old
with warnings.catch_warnings(record=True) as seen:
    warnings.simplefilter('default', DeprecationWarning)
    for i in range(2):
        shutil.unpack_archive(name, 'twice')
    print('default', len(seen))
