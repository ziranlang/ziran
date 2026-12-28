# Covers: stdlib.zipfile
# Calls: stdlib.zipfile.PyZipFile stdlib.zipfile.PyZipFile.close stdlib.zipfile.PyZipFile.extract stdlib.zipfile.PyZipFile.extractall stdlib.zipfile.PyZipFile.getinfo stdlib.zipfile.PyZipFile.infolist stdlib.zipfile.PyZipFile.mkdir stdlib.zipfile.PyZipFile.namelist stdlib.zipfile.PyZipFile.open stdlib.zipfile.PyZipFile.printdir stdlib.zipfile.PyZipFile.read stdlib.zipfile.PyZipFile.testzip stdlib.zipfile.PyZipFile.write stdlib.zipfile.PyZipFile.writestr
from io import BytesIO, StringIO
from zipfile import PyZipFile, ZipFile, ZIP_DEFLATED
import os

with open('module.py', 'w') as f:
    f.write('x = 42\n')
stream = BytesIO()
writer = PyZipFile(stream, 'w', ZIP_DEFLATED, optimize=1)
print(type(writer).__name__, isinstance(writer, ZipFile), writer.compression)
writer.mkdir('pkg')
writer.writestr('pkg/__init__.py', b'')
writer.write('module.py', 'pkg/module.py')
with writer.open('data', 'w') as member:
    member.write(b'payload')
print(writer.close(), stream.closed)
with PyZipFile(stream) as reader:
    print(reader.namelist(), reader.testzip())
    for item in reader.infolist():
        print(item.filename, item.is_dir(), reader.getinfo(item.filename) is item, reader.read(item))
    listing = StringIO()
    reader.printdir(file=listing)
    for row in listing.getvalue().splitlines()[1:]:
        print(row.split()[0], row.split()[-1])
    print(reader.extract('data', 'one'))
    print(reader.extractall('two', ['pkg/module.py']))
for name in ('one/data', 'two/pkg/module.py'):
    with open(name, 'rb') as f:
        print(f.read())
    os.remove(name)
os.rmdir('two/pkg')
os.rmdir('two')
os.rmdir('one')
os.remove('module.py')
