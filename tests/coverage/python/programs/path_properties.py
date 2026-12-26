# Covers: stdlib.pathlib
# Reads: stdlib.pathlib.PosixPath.anchor stdlib.pathlib.PosixPath.drive stdlib.pathlib.PosixPath.name stdlib.pathlib.PosixPath.parent stdlib.pathlib.PosixPath.parents stdlib.pathlib.PosixPath.parts stdlib.pathlib.PosixPath.root stdlib.pathlib.PosixPath.stem stdlib.pathlib.PosixPath.suffix stdlib.pathlib.PosixPath.suffixes stdlib.pathlib.PurePosixPath.anchor stdlib.pathlib.PurePosixPath.drive stdlib.pathlib.PurePosixPath.name stdlib.pathlib.PurePosixPath.parent stdlib.pathlib.PurePosixPath.parents stdlib.pathlib.PurePosixPath.parts stdlib.pathlib.PurePosixPath.root stdlib.pathlib.PurePosixPath.stem stdlib.pathlib.PurePosixPath.suffix stdlib.pathlib.PurePosixPath.suffixes stdlib.pathlib.PureWindowsPath.anchor stdlib.pathlib.PureWindowsPath.drive stdlib.pathlib.PureWindowsPath.name stdlib.pathlib.PureWindowsPath.parent stdlib.pathlib.PureWindowsPath.parents stdlib.pathlib.PureWindowsPath.parts stdlib.pathlib.PureWindowsPath.root stdlib.pathlib.PureWindowsPath.stem stdlib.pathlib.PureWindowsPath.suffix stdlib.pathlib.PureWindowsPath.suffixes
from pathlib import PurePosixPath, PosixPath, PureWindowsPath

for cls in (PurePosixPath, PosixPath, PureWindowsPath):
    for text in ('src/data.tar.gz', '/tmp/.profile', 'C:/a/b.py', 'docs/'):
        item = cls(text)
        print(item.anchor, item.drive, item.root, item.parts)
        print(item.name, item.stem, item.suffix, item.suffixes)
        print(str(item.parent), [str(x) for x in item.parents])
