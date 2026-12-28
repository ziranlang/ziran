# Covers: stdlib.shutil
# Calls: stdlib.shutil.unpack_archive
from pathlib import Path
import shutil

for name in ('bad.tar', 'bad.zip', 'bad.tgz'):
    Path(name).write_bytes(b'bad archive')
    try:
        shutil.unpack_archive(name, 'output')
    except shutil.ReadError as error:
        print(type(error).__name__, str(error), Path('output').exists())
