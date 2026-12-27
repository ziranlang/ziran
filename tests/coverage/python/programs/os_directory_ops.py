# Covers: stdlib.os.mkdir stdlib.os.makedirs stdlib.os.removedirs stdlib.os.rmdir stdlib.os.rename stdlib.os.replace stdlib.os.renames stdlib.os.listdir stdlib.os.unlink stdlib.os.remove stdlib.os.chmod stdlib.os.link stdlib.os.symlink stdlib.os.readlink
import os
from pathlib import Path

root = Path('workspace')
print(os.mkdir(root), os.makedirs('workspace/data/nested/'))
print(os.makedirs('workspace/data/nested', exist_ok=True))
try:
    os.mkdir(root)
except FileExistsError as error:
    print(type(error).__name__)
with open('workspace/source', 'wb') as file:
    file.write(b'payload')
print(os.link('workspace/source', 'workspace/second'))
print(os.chmod('workspace/source', 0o640), Path('workspace/second').stat().st_mode & 0o777)
print(os.rename('workspace/source', 'workspace/dest'))
print(os.symlink('dest', 'workspace/ref'), os.readlink('workspace/ref'), os.readlink(b'workspace/ref'))
print(sorted(os.listdir(root)), sorted(os.listdir(b'workspace')))
print(os.unlink('workspace/ref'), os.remove('workspace/second'))
print(os.renames('workspace/dest', 'workspace/new/path/file'))
print(sorted(os.listdir(root)), os.listdir('workspace/new/path'))
with open('workspace/result', 'wb') as file:
    file.write(b'old')
print(os.replace('workspace/new/path/file', 'workspace/result'))
with open('workspace/result', 'rb') as file:
    print(file.read())
print(os.removedirs('workspace/data/nested'), os.removedirs('workspace/new/path'))
print(os.listdir(root), os.remove('workspace/result'), os.rmdir(root), root.exists())
