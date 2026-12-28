# Covers: stdlib.pkgutil
import os
import sys
import pkgutil
import zipfile

for directory in ('left', 'right', 'left/example', 'left/hidden', 'right/example', 'right/plain'):
    os.mkdir(directory)
for file in ('left/example/__init__.py', 'left/example/sub.py', 'left/example.py',
             'left/hidden/sub.py', 'left/solo.py', 'left/multi.part.py', 'left/other.txt',
             'left/__init__.py', 'left/niño.py', 'right/solo.py', 'right/plain/__init__.py',
             'right/new.py', 'right/thing.pyc'):
    with open(file, 'w') as stream:
        stream.write('value = 42\n')
with open('left/example.pkg', 'w') as stream:
    stream.write('# note\n\nvirtual\nvirtual\n')
with zipfile.ZipFile('bundle.zip', 'w') as archive:
    for name in ('single.py', 'abc/__init__.py', 'abc/inner.py', 'a/m.py', 'a/pkg/__init__.py',
                 'single.pyc', 'z.log', 'two.dots.py', '__init__.py'):
        archive.writestr(name, b'pass\n')
for paths in (['left', 'right', 'missing'], ['right', 'left'], ['bundle.zip'], ['bundle.zip/a']):
    print([(info.name, info.ispkg) for info in pkgutil.iter_modules(paths, 'root.')])
print(pkgutil.get_importer('left') is pkgutil.get_importer(b'left'))
print(pkgutil.get_importer('left/other.txt') is None)
try:
    list(pkgutil.iter_modules('left'))
except ValueError as error:
    print(str(error))
orig = sys.path[:]
try:
    sys.path[:] = ['left', None, 'right']
    base = [os.path.abspath('left/example')]
    result = pkgutil.extend_path(base, 'example')
    print(base == [os.path.abspath('left/example')], [os.path.relpath(x) for x in result])
    print(pkgutil.extend_path(('a',), 'example'))
finally:
    sys.path[:] = orig
