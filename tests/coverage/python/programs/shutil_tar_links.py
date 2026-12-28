# Covers: stdlib.shutil
# Calls: stdlib.shutil.make_archive stdlib.shutil.unpack_archive
from pathlib import Path
import os
import shutil
import tarfile

Path('folder').mkdir()
Path('folder/file').write_bytes(b'contents')
os.link('folder/file', 'folder/hard')
Path('folder/sym').symlink_to('file')
name = shutil.make_archive('sample', 'tar', base_dir='folder')
with tarfile.open(name) as archive:
    for item in archive:
        print(item.name, item.islnk(), item.issym(), item.linkname)
shutil.unpack_archive(name, 'out', filter='data')
print(os.path.samefile('out/folder/file', 'out/folder/hard'), os.readlink('out/folder/sym'))
print(Path('out/folder/hard').read_bytes(), Path('out/folder/sym').read_bytes())
