# Covers: stdlib.zipfile stdlib.zipfile.BadZipFile
from io import BytesIO
import zipfile

for data in [b'', b'PK\x03\x04', b'invalid data'*8]:
    print(zipfile.is_zipfile(BytesIO(data)))
    try:
        zipfile.ZipFile(BytesIO(data))
    except zipfile.BadZipFile as e:
        print(e)
stream = BytesIO()
with zipfile.ZipFile(stream, 'w') as z:
    z.writestr('test.txt', b'payload')
    try:
        z.getinfo('missing')
    except KeyError as e:
        print(e.args)
try:
    z.read('test.txt')
except ValueError as e:
    print(e)
raw = bytearray(stream.getvalue())
raw[38] = 7
with zipfile.ZipFile(BytesIO(raw)) as z:
    print(z.testzip())
    try:
        z.read('test.txt')
    except zipfile.BadZipFile as e:
        print(e)
try:
    zipfile.ZipInfo('a', (1979, 1, 1, 0, 0, 0))
except ValueError as e:
    print(e)
