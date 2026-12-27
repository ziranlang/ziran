# Covers: stdlib.tempfile
import tempfile
import os
from pathlib import Path

with tempfile.TemporaryDirectory(prefix='prefix-', suffix='.tree', dir=Path('.')) as root:
    print(os.path.isabs(root), os.path.basename(root).startswith('prefix-'), root.endswith('.tree'))
    print(os.stat(root).st_mode & 0o777)
    names = set()
    for i in range(8):
        fd, name = tempfile.mkstemp(prefix='new-', suffix='.log', dir=root)
        names.add(name)
        print(os.path.dirname(name) == root, name.endswith('.log'), os.get_inheritable(fd))
        print(os.fstat(fd).st_mode & 0o777, os.write(fd, b'file'), os.pread(fd, 4, 0))
        os.close(fd)
    print(len(names))
    directory = tempfile.mkdtemp(dir=os.fsencode(root), prefix=b'byte-', suffix=b'.dir')
    print(isinstance(directory, bytes), os.path.isdir(directory), directory.endswith(b'.dir'))
    try:
        tempfile.mkstemp(dir=root, prefix=b'mixed')
    except TypeError as error:
        print(str(error))
print(os.path.exists(root))
