# Covers: stdlib.os.scandir stdlib.os.DirEntry stdlib.os.fspath
# Reads: stdlib.os.DirEntry.name stdlib.os.DirEntry.path
import os

os.makedirs('folder/inner')
for path in ('folder', 'folder/', b'folder', b'folder/'):
    with os.scandir(path) as children:
        entry = next(children)
        print(entry.name, entry.path, os.fspath(entry), isinstance(entry, os.DirEntry))
        print(os.DirEntry.name.__get__(entry), os.DirEntry.path.__get__(entry))
        try:
            entry.name = 'changed'
        except AttributeError as error:
            print(str(error), entry.name)
try:
    os.DirEntry()
except TypeError as error:
    print(str(error))
