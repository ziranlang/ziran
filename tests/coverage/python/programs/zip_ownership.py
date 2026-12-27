# Covers: stdlib.zipfile.ZipFile stdlib.zipfile.ZipFile.fp
from io import BytesIO
import zipfile

print(zipfile.ZipFile.fp is None)
stream = BytesIO()
archive = zipfile.ZipFile(stream, 'w')
print(archive.fp is stream, archive.fp.closed)
archive.writestr('item', b'payload')
archive.close()
print(archive.fp is None, stream.closed)
with zipfile.ZipFile(stream) as reader:
    print(reader.fp is stream, reader.read('item'))
print(reader.fp is None, stream.closed)
with zipfile.ZipFile('owned.zip', 'w') as writer:
    owned = writer.fp
    print(owned.closed)
print(writer.fp is None, owned.closed)
