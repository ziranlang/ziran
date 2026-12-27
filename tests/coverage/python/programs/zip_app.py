# Covers: stdlib.zipapp stdlib.zipfile stdlib.zipapp.ZipAppError
# Calls: stdlib.zipapp.create_archive stdlib.zipapp.get_interpreter
from pathlib import Path
from io import BytesIO
import zipapp, zipfile

Path('app').mkdir()
Path('app/main.py').write_text('def run():\n    print(42)\n')
Path('app/note.txt').write_text('notes')
for compress in [False, True]:
    out = BytesIO()
    zipapp.create_archive('app', out, interpreter='/usr/bin/python3', main='main:run', compressed=compress)
    out.seek(0)
    print(zipapp.get_interpreter(out))
    with zipfile.ZipFile(out) as z:
        print(z.namelist(), z.testzip(), z.read('__main__.py').decode().splitlines())
        print([x.compress_type for x in z.infolist()])
    out.seek(0)
    copy = BytesIO()
    zipapp.create_archive(out, copy)
    copy.seek(0)
    print(zipapp.get_interpreter(copy))
    with zipfile.ZipFile(copy) as z:
        print(z.namelist(), z.testzip(), z.read('note.txt').decode())
for entry in [None, 'missing', 'bad name:fn']:
    try:
        zipapp.create_archive('app', BytesIO(), main=entry)
    except zipapp.ZipAppError as e:
        print(e)
