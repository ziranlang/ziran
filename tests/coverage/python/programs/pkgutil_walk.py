# Covers: stdlib.pkgutil
import os
import pkgutil
import sys
import zipfile
import zipimport

os.mkdir('tree')
os.mkdir('tree/p')
os.mkdir('tree/ns')
for item in ('p/__init__.py', 'p.py', 'p.pyc', 's.py', 's.pyc', 'ns/child.py',
             'abc.cpython-313-x86_64-linux-gnu.so', 'bad.cpython-wrong.so', 'other.abi3.so'):
    with open('tree/' + item, 'wb') as stream:
        stream.write(b'')
with zipfile.ZipFile('tree.zip', 'w') as archive:
    for item in ('p/__init__.py', 'p/__init__.pyc', 'p/child.py', 's.py', 's.pyc', 'ns/'):
        archive.writestr(item, b'')
for path in ('tree', 'tree.zip'):
    finder = pkgutil.get_importer(path)
    print(isinstance(finder, zipimport.zipimporter))
    print(list(pkgutil.iter_importer_modules(finder, 'lib.')))
    errors = []
    for info in pkgutil.walk_packages([path], 'test_missing_root.', errors.append):
        print(isinstance(info, pkgutil.ModuleInfo), info.module_finder is finder, info.name, info.ispkg)
    print(errors)
print(list(pkgutil.iter_importer_modules(None)))
print(list(pkgutil.iter_importers('sys.missing')))
try:
    list(pkgutil.iter_importers('.relative'))
except ImportError as error:
    print(str(error))
old = sys.path[:]
try:
    sys.path[:] = ['tree', 'tree.zip']
    for name in ('ns', 'p', 's', 'absent'):
        print(name, [os.path.relpath(part) for part in pkgutil.extend_path([], name)])
finally:
    sys.path[:] = old
