# Covers: stdlib.shutil
# Calls: stdlib.shutil.unpack_archive
from pathlib import Path
import os
import shutil
import zipfile

with zipfile.ZipFile('names.zip', 'w') as z:
    z.writestr('valid/', b'')
    z.writestr('valid/file', b'ok')
    z.writestr('../outside', b'skip')
    z.writestr('two..dots', b'skip')
    z.writestr('valid/../extra', b'skip')
shutil.unpack_archive('names.zip', 'output')
print(sorted(os.listdir('output')), os.listdir('output/valid'), Path('output/valid/file').read_bytes(), Path('outside').exists())
