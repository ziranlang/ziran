# Covers: stdlib.shutil
# Calls: stdlib.shutil.make_archive stdlib.shutil.unpack_archive
from pathlib import Path
import os
import shutil

kind = 'gztar'
Path('root/empty').mkdir(parents=True)
Path('root/a').mkdir()
Path('root/a/é').write_bytes(b'archive\x00\xff')
Path('root/message').write_text('hello')
start = os.getcwd()
preview = shutil.make_archive('preview/sample', kind, root_dir='root', dry_run=True)
print(os.path.basename(preview), Path('preview').exists())
name = shutil.make_archive('out/sample', kind, root_dir='root')
print(os.path.basename(name), os.path.isabs(name), os.getcwd() == start)
data = Path(name).read_bytes()
print(data[257:262] if kind == 'tar' else data[:2] if kind == 'zip' else data[:3] if kind == 'bztar' else data[:6] if kind == 'xztar' else data[:2])
for fmt, folder in ((None, 'auto'), (kind, 'explicit')):
    if kind == 'zip':
        print(shutil.unpack_archive(name, folder, fmt))
    else:
        print(shutil.unpack_archive(name, folder, fmt, filter='data'))
    print(sorted(os.listdir(folder)), Path(folder, 'empty').is_dir(), Path(folder, 'a/é').read_bytes(), Path(folder, 'message').read_text())
