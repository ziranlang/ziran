# Covers: stdlib.os.pathconf stdlib.os.fpathconf
import os
import posix
from pathlib import Path

with open('entry', 'wb') as file:
    fd = file.fileno()
    for name, key in sorted(os.pathconf_names.items()):
        value = os.pathconf(path=Path('entry'), name=name)
        # Link counts depend on the filesystem. Every access to this inode
        # must report the same limit, including numeric queries through posix.
        assert value == os.pathconf(b'entry', key) == os.fpathconf(file, name)
        assert value == posix.fpathconf(fd, key) == os.pathconf(fd, name)
        print(name, value > 1 if name == 'PC_LINK_MAX' else value)
    original = os.pathconf_names['PC_NAME_MAX']
    os.pathconf_names['PC_NAME_MAX'] = os.pathconf_names['PC_PATH_MAX']
    print(os.pathconf('.', 'PC_NAME_MAX'), os.fpathconf(fd, original))
    os.pathconf_names['PC_NAME_MAX'] = original
    os.unlink('entry')
    print(os.fpathconf(fd, 'PC_FILESIZEBITS'))


def query(fn, target, name):
    try:
        value = fn(target, name)
        if name == 'PC_LINK_MAX' and target == '.':
            return value > 1
        return value
    except OSError as error:
        return ('error', error.errno)


reader, writer = os.pipe()
os.close(writer)
try:
    for name in sorted(os.pathconf_names):
        print(name, query(os.pathconf, '.', name), query(os.pathconf, 'missing', name),
              query(os.pathconf, '', name), query(os.fpathconf, reader, name),
              query(os.fpathconf, writer, name))
finally:
    os.close(reader)

for call in (lambda: os.pathconf('missing', 'PC_NAME_MAX'),
             lambda: os.pathconf(b'missing', 'PC_SOCK_MAXBUF'),
             lambda: os.fpathconf(reader, 'PC_NAME_MAX'),
             lambda: os.fpathconf(-2, 'PC_NAME_MAX'),
             lambda: os.pathconf('.', 'missing'), lambda: os.pathconf('.', 12345),
             lambda: os.pathconf('.', 1.25), lambda: os.pathconf('.', b'PC_NAME_MAX'),
             lambda: os.pathconf('.', 1 << 42), lambda: os.pathconf(None, 0)):
    try:
        print(call())
    except (OSError, TypeError, ValueError, OverflowError) as error:
        print(type(error).__name__, str(error))
