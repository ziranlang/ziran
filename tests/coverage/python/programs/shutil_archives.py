# Covers: stdlib.shutil
# Calls: stdlib.shutil.get_archive_formats stdlib.shutil.get_unpack_formats stdlib.shutil.make_archive stdlib.shutil.unpack_archive
import os
from pathlib import Path
import shutil
import tarfile
import zipfile

print(shutil.get_archive_formats())
print(shutil.get_unpack_formats())
Path('tree/sub/empty').mkdir(parents=True)
Path('tree/sub/message').write_bytes(b'archive\x00\xff')
Path('tree/skip').write_text('outside')
start = os.getcwd()
for kind in ('tar', 'zip', 'gztar', 'bztar', 'xztar'):
    preview = shutil.make_archive('preview', kind, 'tree', 'sub', dry_run=True)
    print(os.path.basename(preview), os.path.exists(preview))
    name = shutil.make_archive('out/' + kind, kind, root_dir='tree', base_dir='sub')
    print(os.path.basename(name), os.getcwd() == start)
    if kind == 'zip':
        with zipfile.ZipFile(name) as z:
            print(sorted(z.namelist()), z.read('sub/message'))
        print(shutil.unpack_archive(name, kind))
    else:
        with tarfile.open(name) as t:
            print(sorted(t.getnames()), t.extractfile('sub/message').read())
        print(shutil.unpack_archive(name, kind, filter='data'))
    print(Path(kind, 'sub/empty').is_dir(), Path(kind, 'sub/message').read_bytes(), Path(kind, 'skip').exists())
