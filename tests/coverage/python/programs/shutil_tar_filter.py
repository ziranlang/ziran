# Covers: stdlib.shutil
# Calls: stdlib.shutil.make_archive stdlib.shutil.unpack_archive
from pathlib import Path
import shutil

Path('tree').mkdir()
Path('tree/a').write_bytes(b'take')
Path('tree/b').write_bytes(b'leave')
seen = []


def select(member, destination):
    seen.append((member.name, destination))
    if member.name.endswith('/b'):
        return None
    return member


for fmt in ('tar', 'gztar', 'bztar', 'xztar'):
    seen.clear()
    out = shutil.make_archive('data', fmt, base_dir='tree')
    print(shutil.unpack_archive(out, fmt, filter=select), seen)
    print(Path(fmt, 'tree/a').read_bytes(), Path(fmt, 'tree/b').exists())
