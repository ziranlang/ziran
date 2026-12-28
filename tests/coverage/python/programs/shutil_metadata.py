# Covers: stdlib.shutil.copystat stdlib.shutil.copy2
import os
from pathlib import Path
import shutil

src = Path('original')
src.write_bytes(b'\x00\xffdata')
os.setxattr(src, 'user.note', b'\x00test\xff')
os.utime(src, ns=(1234567890123456789, 1643210000123456789))
os.chmod(src, 0o641)
target = Path('target')
target.write_bytes(b'untouched')
os.setxattr(target, 'user.extra', b'keep')
print(shutil.copystat(src, target))
meta = os.stat(target)
print(meta.st_mode & 0o777, meta.st_atime_ns, meta.st_mtime_ns)
print(target.read_bytes(), sorted(os.listxattr(target)), os.getxattr(target, 'user.note'))
Path('output').mkdir()
name = shutil.copy2(src, Path('output'))
print(name, type(name).__name__, Path(name).read_bytes(), os.stat(name).st_mtime_ns)
print(os.getxattr(name, 'user.note'), shutil.copy2(src, target) is target)
print(target.read_bytes(), os.getxattr(target, 'user.extra'))
Path('alias').symlink_to(src)
os.utime('alias', ns=(111222333, 201002003), follow_symlinks=False)
print(shutil.copy2('alias', 'mirror', follow_symlinks=False))
print(os.readlink('mirror'), os.lstat('mirror').st_mtime_ns, os.stat('mirror').st_mtime_ns)
print(shutil.copy2('alias', 'regular'), Path('regular').is_symlink())
try:
    shutil.copystat('missing', target)
except FileNotFoundError as exc:
    print(type(exc).__name__, exc.filename)
