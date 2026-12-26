# Covers: stdlib.ntpath
# Calls: stdlib.ntpath.basename stdlib.ntpath.commonpath stdlib.ntpath.join stdlib.ntpath.normcase stdlib.ntpath.normpath stdlib.ntpath.relpath stdlib.ntpath.split stdlib.ntpath.splitext stdlib.ntpath.splitroot
import ntpath as nt

for p in [b'C:/Folder/..//file.txt', b'c:relative', b'//host/share/X', b'.config', b'../a/\xff.dat']:
    print(nt.splitroot(p), nt.split(p), nt.splitext(p), nt.normcase(p), nt.normpath(p))
print(nt.commonpath([b'C:/Folder/a', b'c:/folder/b']), nt.join(b'c:', b'foo', b'x.py'))
print(nt.relpath(b'C:/foo/a', b'C:/bar/b'))
class Path:
    def __fspath__(self):
        return 'Z:/folder/name'
print(nt.basename(Path()), nt.join(Path(), 'file'))
