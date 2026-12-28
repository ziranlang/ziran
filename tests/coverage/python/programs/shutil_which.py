# Covers: stdlib.shutil.which
from pathlib import Path
import os
import shutil

for folder in ('first', 'second', 'folder'):
    Path(folder).mkdir()
for name, mode in [('first/tool', 0o644), ('second/tool', 0o755), ('local', 0o700)]:
    Path(name).write_bytes(b'tool')
    os.chmod(name, mode)
Path('first/link').symlink_to('../second/tool')
Path('first/broken').symlink_to('missing')
path = 'first:first:second'
for cmd in ('tool', 'link', 'broken', 'missing', 'second/tool', './local', 'first/tool'):
    print(cmd, shutil.which(cmd, path=path), shutil.which(cmd, os.F_OK, path))
print(shutil.which('local', path=''), shutil.which('local', path='first::second'))
print(shutil.which('folder', path=':'), shutil.which(b'tool', path=path))
print(shutil.which('tool', path=b'second'), shutil.which(b'first/link', path=''))
os.environ['PATH'] = 'second:first'
print(shutil.which('tool'), shutil.which('link'))
os.environ['PATH'] = ''
print(shutil.which('local'))
