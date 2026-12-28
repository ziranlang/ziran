# Covers: stdlib.zipfile.PyZipFile stdlib.zipfile.PyZipFile.fp
# Reads: stdlib.zipfile.PyZipFile.comment
import zipfile
from io import BytesIO

print(zipfile.PyZipFile.fp is None)
buf = BytesIO()
with zipfile.PyZipFile(buf, mode='w') as archive:
    print(archive.fp is buf, archive.comment)
    archive.comment = b'package'
    archive.writestr('main.py', 'print(42)')
print(archive.fp is None, buf.closed)
with zipfile.PyZipFile(buf) as reader:
    print(reader.comment, reader.fp is buf, reader.read('main.py'))
