# Covers: stdlib.pathlib.PureWindowsPath.as_posix stdlib.pathlib.PureWindowsPath.as_uri stdlib.pathlib.PureWindowsPath.full_match stdlib.pathlib.PureWindowsPath.is_absolute stdlib.pathlib.PureWindowsPath.is_relative_to stdlib.pathlib.PureWindowsPath.is_reserved stdlib.pathlib.PureWindowsPath.joinpath stdlib.pathlib.PureWindowsPath.match stdlib.pathlib.PureWindowsPath.relative_to stdlib.pathlib.PureWindowsPath.with_name stdlib.pathlib.PureWindowsPath.with_segments stdlib.pathlib.PureWindowsPath.with_stem stdlib.pathlib.PureWindowsPath.with_suffix
import pathlib as p

item = p.PureWindowsPath('C:/app/docs/image.tar.gz')
print(p.PureWindowsPath.is_absolute(item), p.PureWindowsPath.as_posix(item), p.PureWindowsPath.as_uri(item), p.PureWindowsPath.is_reserved(item))
print(p.PureWindowsPath.joinpath(item, 'subdir'), p.PureWindowsPath.with_segments(item, 'abc', 'def'))
print(p.PureWindowsPath.is_relative_to(item, 'C:/app'), p.PureWindowsPath.relative_to(item, 'C:/app'))
print(p.PureWindowsPath.full_match(item, 'C:/app/**/*.gz'), p.PureWindowsPath.match(item, '*.gz'))
print(p.PureWindowsPath.with_name(item, 'abc.txt'), p.PureWindowsPath.with_stem(item, 'archive'), p.PureWindowsPath.with_suffix(item, '.zip'))
print(p.PureWindowsPath.is_reserved(p.PureWindowsPath('CON.txt')))
