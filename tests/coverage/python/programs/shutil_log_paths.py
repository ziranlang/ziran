# Covers: stdlib.shutil
# Calls: stdlib.shutil.make_archive stdlib.shutil.unpack_archive
import os
from pathlib import Path
import shutil


class Log:
    def info(self, message, *args):
        print(message % args)


Path('src/folder').mkdir(parents=True)
Path('src/folder/a').write_bytes(b'one')
for fmt in ('tar', 'zip'):
    output = shutil.make_archive(Path('packs') / fmt, fmt, root_dir=Path('src'),
                                 base_dir='folder', logger=Log())
    print(os.path.basename(output), os.path.isabs(output))
    shutil.unpack_archive(Path(output), extract_dir=Path(fmt))
    print(Path(fmt, 'folder', 'a').read_bytes())
    preview = shutil.make_archive('unused/test', fmt, root_dir='src', logger=Log(), dry_run=1)
    print(os.path.basename(preview), Path('unused').exists())
