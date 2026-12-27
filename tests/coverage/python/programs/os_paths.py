# Covers: stdlib.os.altsep stdlib.os.curdir stdlib.os.defpath stdlib.os.devnull stdlib.os.extsep stdlib.os.fspath stdlib.os.linesep stdlib.os.name stdlib.os.pardir stdlib.os.pathsep stdlib.os.sep
import os
from os import path, sep
from pathlib import PurePosixPath

print(os.name, os.sep, os.curdir, os.pardir, os.extsep, os.pathsep, os.altsep)
print(os.devnull, repr(os.linesep), os.defpath.split(os.pathsep))
print(path.join('app', 'data'), os.path.normpath('tmp/../app/./data'), sep == os.sep)


class BytePath:
    def __fspath__(self):
        return b'file.dat'


class BadPath:
    def __fspath__(self):
        return 12


for value in ('file', b'bin', PurePosixPath('app', 'test'), BytePath(), BadPath(), 2, None):
    try:
        result = os.fspath(path=value)
        print(repr(result), result is value)
    except TypeError as error:
        print(str(error))

import os.path
import posixpath
print(os.path is path, os.path is posixpath, os.path.join('aa', 'bb'), os.path.normpath('a/./b'))
