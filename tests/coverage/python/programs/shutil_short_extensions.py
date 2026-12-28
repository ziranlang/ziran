# Covers: stdlib.shutil
# Calls: stdlib.shutil.make_archive stdlib.shutil.unpack_archive
from pathlib import Path
import shutil

Path('source').mkdir()
Path('source/input').write_bytes(b'payload')
for fmt, ext in (('gztar', '.tgz'), ('bztar', '.tbz2'), ('xztar', '.txz')):
    archive = shutil.make_archive('archive', fmt, base_dir='source')
    path = Path('data' + ext)
    Path(archive).rename(path)
    print(fmt, shutil.unpack_archive(path, fmt, filter='data'))
    print(Path(fmt, 'source/input').read_bytes())
    path.rename('archive.other')
    try:
        shutil.unpack_archive('archive.other', 'unknown')
    except shutil.ReadError as error:
        print(str(error), Path('unknown').exists())
    print(shutil.unpack_archive('archive.other', 'named', fmt, filter='data'))
    print(Path('named/source/input').read_bytes())
