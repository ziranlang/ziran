# Covers: stdlib.ntpath stdlib.ntpath.altsep stdlib.ntpath.curdir stdlib.ntpath.defpath stdlib.ntpath.devnull stdlib.ntpath.extsep stdlib.ntpath.pardir stdlib.ntpath.pathsep stdlib.ntpath.sep stdlib.ntpath.supports_unicode_filenames
# Calls: stdlib.ntpath.dirname stdlib.ntpath.isabs stdlib.ntpath.splitdrive
import ntpath as nt

print(nt.sep, nt.altsep, nt.curdir, nt.pardir, nt.pathsep, nt.defpath, nt.extsep, nt.devnull, nt.supports_unicode_filenames)
for p in ['', 'file', 'C:', 'c:relative', 'C:/Windows/System.ini', '/tmp/x', 'D:\\', 'D:\\a//b/',
          '//server/share', '//host/data/a/b', '//?/UNC/share/name/p', '//?/C:/app', '//./pipe/name',
          'folder/.env', '/...a.b', 'C:foo.txt', 'a.b/c', 'c:/../a/./b/..', '../..', 'Ünicode/file.δ']:
    print(nt.splitroot(p), nt.splitdrive(p), nt.isabs(p))
    print(nt.split(p), nt.basename(p), nt.dirname(p), nt.splitext(p))
    print(nt.normpath(p), nt.normcase(p))
