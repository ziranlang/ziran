# Covers: stdlib.zipfile.ZipFile stdlib.zipfile.PyZipFile
# Calls: stdlib.zipfile.ZipFile.setpassword stdlib.zipfile.PyZipFile.setpassword
from io import BytesIO
from zipfile import PyZipFile, ZipFile

for kind in (ZipFile, PyZipFile):
    stream = BytesIO()
    with kind(stream, 'w') as archive:
        print(archive.pwd)
        for value in (b'first', 'text', bytearray(b'x'), memoryview(b'x'), 1,
                      b'', b'second', '', False, [], None):
            try:
                print(archive.setpassword(pwd=value), archive.pwd)
            except TypeError as error:
                print(str(error), archive.pwd)
        archive.setpassword(b'default')
        try:
            archive.open('ignored', 'w', pwd=b'explicit')
        except ValueError as error:
            print(str(error), archive.namelist())
        archive.writestr('item', b'plain')
    with kind(stream) as reader:
        reader.setpassword(b'other')
        print(reader.pwd, reader.read('item'), reader.read('item', pwd=b'override'))
        print(reader.setpassword(None), reader.pwd)
    archive.setpassword(None)
    print(archive.pwd)
