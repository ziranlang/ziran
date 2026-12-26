# Covers: stdlib.zipfile stdlib.pathlib
# Calls: stdlib.zipfile.ZipFile.write
from pathlib import Path
import zipfile

Path('message.txt').write_text('ziran\n世界\n')
with zipfile.ZipFile('data.zip', 'x', compression=zipfile.ZIP_DEFLATED) as z:
    z.write('message.txt', 'docs/message.txt')
    with z.open('numbers', 'w') as f:
        print(f.write(b'12'), f.write(b'34'))
print(zipfile.is_zipfile('data.zip'), zipfile.is_zipfile('message.txt'))
with zipfile.ZipFile('data.zip', 'a') as z:
    z.writestr('late', 'extra')
with zipfile.ZipFile('data.zip') as z:
    print(z.filename, z.mode, z.namelist(), z.testzip())
    print(z.read('docs/message.txt').decode().splitlines(), list(z.read('numbers')), list(z.read('late')))
    with z.open('docs/message.txt') as f:
        print(list(f.readline()), f.seek(0), list(f.read(5)))
