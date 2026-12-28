# Covers: stdlib.shutil.copytree stdlib.shutil.copy2
from pathlib import Path
import os
import shutil

Path('source').mkdir()
Path('source/data').write_text('contents')
Path('source/ref').symlink_to('data')
for i, name in enumerate(('source/data', 'source/ref', 'source')):
    os.utime(name, ns=(12345, 1234567890000000000 + i), follow_symlinks=False)
print(shutil.copytree('source', 'out', symlinks=True))
for name in ('out/data', 'out/ref', 'out'):
    print(name, os.lstat(name).st_mtime_ns)
print(shutil.copy2('source/data', 'out'), Path('out/data').read_text())
