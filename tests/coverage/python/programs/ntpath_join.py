# Covers: stdlib.ntpath
# Calls: stdlib.ntpath.abspath stdlib.ntpath.commonprefix stdlib.ntpath.ismount stdlib.ntpath.realpath
from ntpath import join, commonpath, commonprefix, relpath, abspath, realpath, ismount

for parts in [('C:', 'folder', 'test.py'), ('C:/a', 'c:abc'), ('C:/a', 'D:file'), ('C:/a', '/root'),
              ('//host/share', 'dir', 'a'), ('', 'a', '', 'b'), ('a', 'b', ''), ('a/', 'b\u00e9')]:
    print(join(*parts))
for paths in [['c:/A/b', 'C:/a/x'], ['//host/share/D/a', '//HOST/share/d/b'], ['a/b/c', 'a/./b/d'], ['a/b', 'a/b/c'], ['C:', 'c:abc']]:
    print(commonpath(paths), commonprefix(paths))
for end, start in [('C:/A/b', 'c:/a/c/d'), ('D:/Work/Docs', 'D:/Work'), ('//host/share/x', '//host/share/y'), ('E:/a', 'E:/a')]:
    print(relpath(end, start), abspath(end), realpath(end))
for p in ['C:/', '//server/share/', '//host/share/x', 'C:/Windows']:
    print(ismount(p))
