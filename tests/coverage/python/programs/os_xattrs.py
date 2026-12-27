# Covers: stdlib.os.getxattr stdlib.os.setxattr stdlib.os.listxattr stdlib.os.removexattr stdlib.os.XATTR_CREATE stdlib.os.XATTR_REPLACE
import os
from pathlib import Path

path = Path('data')
fd = os.open(path, os.O_RDWR | os.O_CREAT, 0o600)
os.link('data', 'alias')
os.symlink('data', 'soft')
print(os.setxattr(path, 'user.a', b'\x00one\xff', os.XATTR_CREATE))
print(os.setxattr(fd, b'user.\xff', bytearray(b'xyz')))
print(os.setxattr(b'alias', 'user.empty', b''))
for name in (fd, b'data', path, 'alias', 'soft'):
    for key in sorted(os.listxattr(name)):
        print(os.fsencode(key), os.getxattr(path=name, attribute=key))
print(os.setxattr('soft', 'user.a', memoryview(b'2'), flags=os.XATTR_REPLACE))
print(os.getxattr(fd, 'user.a'), os.listxattr('soft', follow_symlinks=False))
for operation in (lambda: os.setxattr('alias', 'user.a', b'', os.XATTR_CREATE),
                  lambda: os.setxattr(fd, 'user.b', b'', os.XATTR_REPLACE),
                  lambda: os.getxattr('soft', 'user.a', follow_symlinks=False),
                  lambda: os.setxattr('soft', 'user.a', b'', follow_symlinks=False),
                  lambda: os.removexattr(b'alias', 'user.none'),
                  lambda: os.listxattr(fd, follow_symlinks=False),
                  lambda: os.getxattr('missing', 'user.a')):
    try:
        operation()
    except OSError as exc:
        print(type(exc).__name__, exc.errno, exc.filename == fd)
    except ValueError as exc:
        print(str(exc))
os.unlink('data')
os.unlink('alias')
print(os.getxattr(fd, 'user.a'))
for key in sorted(os.listxattr(fd)):
    print(os.removexattr(fd, key))
print(os.listxattr(fd))
os.close(fd)
