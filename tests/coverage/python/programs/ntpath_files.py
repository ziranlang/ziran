# Covers: stdlib.ntpath stdlib.ntpath.ALLOW_MISSING
# Calls: stdlib.ntpath.exists stdlib.ntpath.expanduser stdlib.ntpath.getatime stdlib.ntpath.getctime stdlib.ntpath.getmtime stdlib.ntpath.getsize stdlib.ntpath.isdevdrive stdlib.ntpath.isdir stdlib.ntpath.isfile stdlib.ntpath.isjunction stdlib.ntpath.islink stdlib.ntpath.lexists stdlib.ntpath.samefile stdlib.ntpath.sameopenfile stdlib.ntpath.samestat
import ntpath as nt
import os

os.mkdir('folder')
with open('folder/data', 'wb') as data:
    data.write(b'one\x00two')
os.link('folder/data', 'alias')
os.symlink('folder/data', 'link')
os.symlink('absent', 'broken')
for name in ('folder', 'folder/data', b'alias', 'link', 'broken', 'absent'):
    print(name, nt.exists(name), nt.lexists(name), nt.isdir(name), nt.isfile(name),
          nt.islink(name), nt.isjunction(name), nt.isdevdrive(name))
for name in ('folder/data', 'alias', b'link'):
    os.utime(name, (12345, 67890))
    print(nt.getsize(name), nt.getatime(name) == 12345, nt.getmtime(name) == 67890,
          nt.getctime(name) == os.stat(name).st_ctime)
    print(nt.samefile(name, 'alias'), nt.samestat(os.stat(name), os.lstat('link')))
fd = os.open('folder/data', os.O_RDONLY)
other = os.open('alias', os.O_RDONLY)
directory = os.open('folder', os.O_RDONLY)
print(nt.sameopenfile(fd, other), nt.sameopenfile(other, directory))
for descriptor in (fd, other, directory):
    os.close(descriptor)
for path in ('plain', '~', '~/docs', '~other\\item', b'~user'):
    print(nt.expanduser(path))
print(nt.ALLOW_MISSING is os.path.ALLOW_MISSING,
      nt.realpath('C:/missing/../file', strict=nt.ALLOW_MISSING))
for name in ('link', 'broken', 'folder/data', 'alias'):
    os.unlink(name)
os.rmdir('folder')


class BytePath:
    def __fspath__(self):
        return b'raw-\xff'


raw = BytePath()
fd = os.open(raw, os.O_WRONLY | os.O_CREAT, 0o600)
os.write(fd, b'abc')
os.close(fd)
print(nt.isfile(raw), nt.getsize(raw), nt.samefile(raw, b'raw-\xff'))
os.unlink(raw)
print(nt.exists(raw))
