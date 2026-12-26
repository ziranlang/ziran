# Covers: stdlib.os stdlib.posixpath stdlib.os.path stdlib.os.path.ALLOW_MISSING stdlib.os.path.altsep stdlib.os.path.curdir stdlib.os.path.defpath stdlib.os.path.devnull stdlib.os.path.extsep stdlib.os.path.pardir stdlib.os.path.pathsep stdlib.os.path.sep stdlib.os.path.supports_unicode_filenames stdlib.posixpath.ALLOW_MISSING stdlib.posixpath.altsep stdlib.posixpath.curdir stdlib.posixpath.defpath stdlib.posixpath.devnull stdlib.posixpath.extsep stdlib.posixpath.pardir stdlib.posixpath.pathsep stdlib.posixpath.sep stdlib.posixpath.supports_unicode_filenames
# Calls: stdlib.os.path.abspath stdlib.os.path.basename stdlib.os.path.commonpath stdlib.os.path.commonprefix stdlib.os.path.dirname stdlib.os.path.expanduser stdlib.os.path.expandvars stdlib.os.path.isabs stdlib.os.path.join stdlib.os.path.normcase stdlib.os.path.normpath stdlib.os.path.realpath stdlib.os.path.relpath stdlib.os.path.split stdlib.os.path.splitdrive stdlib.os.path.splitext stdlib.os.path.splitroot stdlib.posixpath.abspath stdlib.posixpath.basename stdlib.posixpath.commonpath stdlib.posixpath.commonprefix stdlib.posixpath.dirname stdlib.posixpath.expanduser stdlib.posixpath.expandvars stdlib.posixpath.isabs stdlib.posixpath.join stdlib.posixpath.normcase stdlib.posixpath.normpath stdlib.posixpath.realpath stdlib.posixpath.relpath stdlib.posixpath.split stdlib.posixpath.splitdrive stdlib.posixpath.splitext stdlib.posixpath.splitroot
import os.path
import posixpath

for value in ('', 'file', '..', '.a', '//srv/path', '///a/b/', 'a//b/./c/../日.tar.gz'):
    print(os.path.split(value), os.path.dirname(value), os.path.basename(value), os.path.splitext(value))
    print(posixpath.split(value), posixpath.dirname(value), posixpath.basename(value), posixpath.splitext(value))
    print(os.path.normcase(value), os.path.normpath(value), os.path.splitroot(value), os.path.splitdrive(value))
    print(posixpath.normcase(value), posixpath.normpath(value), posixpath.splitroot(value), posixpath.splitdrive(value))
    print(os.path.isabs(value), posixpath.isabs(value), os.path.join('src', value), posixpath.join('src', value))

print(os.path.abspath('/src/../test'), posixpath.abspath('/demo/./index'))
print(os.path.relpath('/src/a', '/src/b'), posixpath.relpath('/src/c', '/src/b'))
print(os.path.expandvars('$ZIRAN_UNKNOWN_ENV/path'), posixpath.expandvars('${ZIRAN_UNKNOWN_ENV}/path'))
print(os.path.expanduser('src/~'), posixpath.expanduser('other/~'))
paths = ['a/src/one', 'a/src/only']
print(os.path.commonpath(paths), os.path.commonprefix(paths))
print(posixpath.commonpath(paths), posixpath.commonprefix(paths))
print(os.path.realpath('/missing/x', strict=os.path.ALLOW_MISSING))
print(posixpath.realpath('/missing/y', strict=posixpath.ALLOW_MISSING))
print(os.path.curdir, os.path.pardir, os.path.sep, os.path.altsep, os.path.extsep,
      os.path.pathsep, os.path.defpath, os.path.devnull, os.path.supports_unicode_filenames)
print(posixpath.curdir, posixpath.pardir, posixpath.sep, posixpath.altsep, posixpath.extsep,
      posixpath.pathsep, posixpath.defpath, posixpath.devnull, posixpath.supports_unicode_filenames)
