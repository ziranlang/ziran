# Covers: stdlib.pathlib.Path.parser stdlib.pathlib.PosixPath.parser stdlib.pathlib.PurePath.parser stdlib.pathlib.PurePosixPath.parser stdlib.pathlib.PureWindowsPath.ntpath stdlib.pathlib.PureWindowsPath.parser stdlib.pathlib.UnsupportedOperation stdlib.pathlib.UnsupportedOperation.add_note stdlib.pathlib.UnsupportedOperation.args stdlib.pathlib.UnsupportedOperation.with_traceback stdlib.pathlib.WindowsPath stdlib.pathlib.WindowsPath.cwd stdlib.pathlib.WindowsPath.from_uri stdlib.pathlib.WindowsPath.home stdlib.pathlib.WindowsPath.ntpath stdlib.pathlib.WindowsPath.parser
import pathlib as p

print(p.PurePath.parser.join('src', 'item'), p.Path.parser.split('/a/b'))
print(p.PosixPath.parser.sep, p.PurePosixPath.parser.normpath('src/./a/../b'))
print(p.PureWindowsPath.parser.join('C:/src', 'docs'), p.PureWindowsPath.ntpath.splitdrive('D:/file'))
print(p.WindowsPath.parser.sep, p.WindowsPath.ntpath.normcase('A/B'))
for call in (lambda: p.WindowsPath('C:/src'), lambda: p.WindowsPath.cwd(),
             lambda: p.WindowsPath.home(), lambda: p.WindowsPath.from_uri('file:///D:/file.txt')):
    try:
        print(call())
    except p.UnsupportedOperation as exc:
        print(p.UnsupportedOperation.args.__get__(exc), isinstance(exc, NotImplementedError))
        print(p.UnsupportedOperation.add_note(exc, 'platform'), exc.__notes__)
        print(p.UnsupportedOperation.with_traceback(exc, None) is exc)
print(p.Path.parser is p.Path('.').parser, p.PurePath.name.__get__(None, p.PurePath) is p.PurePath.name)
try:
    print(p.WindowsPath.from_uri('test'))
except ValueError as exc:
    print(str(exc))
