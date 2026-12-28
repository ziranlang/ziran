# Covers: stdlib.shutil
# Calls: stdlib.shutil.make_archive stdlib.shutil.unpack_archive
from pathlib import Path
import shutil

Path('src').mkdir()
Path('src/data').write_bytes(b'data')
for fmt in ('tar', 'zip'):
    name = shutil.make_archive('pack', fmt, base_dir='src')
    for which in (fmt, None):
        try:
            shutil.unpack_archive(name, 'out', which, filter='invalid')
        except (ValueError, TypeError) as exc:
            print(fmt, which, type(exc).__name__, str(exc), Path('out').exists())
