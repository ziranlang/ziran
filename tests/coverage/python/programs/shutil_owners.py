# Covers: stdlib.shutil.chown
import os
from pathlib import Path
import shutil

root = Path('tree')
root.mkdir()
item = root / 'data'
item.write_text('abc')
link = root / 'link'
link.symlink_to('data')
fd = os.open(root, os.O_RDONLY | os.O_DIRECTORY)
try:
    item.chmod(0o6750)
    print(shutil.chown('link', user=-1, dir_fd=fd, follow_symlinks=False), oct(item.stat().st_mode & 0o7777))
    print(shutil.chown(link, group=-1), oct(item.stat().st_mode & 0o7777))
    for user, group in [(None, None), ('unknown-file-owner-194', None), (None, 'unknown-file-group-194'),
                        ('root', 'root'), (None, 'root'), (-1, -1)]:
        try:
            shutil.chown('missing', user, group, dir_fd=fd)
        except (LookupError, ValueError, OSError) as exc:
            print(type(exc).__name__, str(exc))
finally:
    os.close(fd)
