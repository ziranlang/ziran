# Covers: stdlib.pathlib.WindowsPath.anchor stdlib.pathlib.WindowsPath.as_posix stdlib.pathlib.WindowsPath.as_uri stdlib.pathlib.WindowsPath.drive stdlib.pathlib.WindowsPath.full_match stdlib.pathlib.WindowsPath.is_absolute stdlib.pathlib.WindowsPath.is_relative_to stdlib.pathlib.WindowsPath.is_reserved stdlib.pathlib.WindowsPath.joinpath stdlib.pathlib.WindowsPath.match stdlib.pathlib.WindowsPath.name stdlib.pathlib.WindowsPath.parent stdlib.pathlib.WindowsPath.parents stdlib.pathlib.WindowsPath.parts stdlib.pathlib.WindowsPath.relative_to stdlib.pathlib.WindowsPath.root stdlib.pathlib.WindowsPath.stem stdlib.pathlib.WindowsPath.suffix stdlib.pathlib.WindowsPath.suffixes stdlib.pathlib.WindowsPath.with_name stdlib.pathlib.WindowsPath.with_segments stdlib.pathlib.WindowsPath.with_stem stdlib.pathlib.WindowsPath.with_suffix
# The WindowsPath constructor is unavailable on Linux. Its inherited lexical
# methods and descriptors accept an explicit PureWindowsPath receiver.
import pathlib as p

for raw in ('C:report.tar.gz', 'C:/Work/Report.tar.gz', '//server/share/A B/Report.tar.gz'):
    item = p.PureWindowsPath(raw)
    print(p.WindowsPath.anchor.__get__(item), p.WindowsPath.drive.__get__(item), p.WindowsPath.root.__get__(item))
    print(p.WindowsPath.parts.__get__(item), p.WindowsPath.name.__get__(item), p.WindowsPath.stem.__get__(item))
    print(p.WindowsPath.suffix.__get__(item), p.WindowsPath.suffixes.__get__(item))
    print(p.WindowsPath.parent.__get__(item), [str(path) for path in p.WindowsPath.parents.__get__(item)])
    print(p.WindowsPath.as_posix(item), p.WindowsPath.is_absolute(item), p.WindowsPath.is_reserved(item))
    try:
        print(p.WindowsPath.as_uri(item))
    except ValueError as error:
        print(str(error))
    print(p.WindowsPath.joinpath(item, '/tmp'), p.WindowsPath.with_segments(item, 'D:', 'archive'))
    print(p.WindowsPath.match(item, '*.GZ'), p.WindowsPath.full_match(item, '**/*.gz'))
    print(p.WindowsPath.is_relative_to(item, 'c:/work'), p.WindowsPath.relative_to(item, item.parent))
    print(p.WindowsPath.with_name(item, 'index.txt'), p.WindowsPath.with_stem(item, 'copy'),
          p.WindowsPath.with_suffix(item, '.bz2'))

for item in (p.PureWindowsPath('report.txt'), p.PureWindowsPath('C:/'), p.PureWindowsPath('C:/dir/a\'b.txt')):
    for call in (lambda: p.WindowsPath.with_stem(item, ''),
                 lambda: p.WindowsPath.with_suffix(item, '.'),
                 lambda: p.WindowsPath.with_name(item, 'bad\\name')):
        try:
            print(call())
        except ValueError as error:
            print(str(error))

for name in ('D:', 'D:name', 'file.txt'):
    replaced = p.WindowsPath.with_name(p.PureWindowsPath('old'), name)
    relative = p.WindowsPath.relative_to(p.PureWindowsPath('C:/dir/' + name), 'c:/dir')
    for result in (replaced, relative):
        print(repr(result), result.drive, result.name, result.parts, result.parent)

# A stem without a suffix goes through the same validation as a new name.
for item in (p.PureWindowsPath('file'), p.PureWindowsPath('file.txt')):
    for value in (None, False, 0.0, 42, b'', b'raw', bytearray(b'x'), [], ('x',)):
        for method in (p.WindowsPath.with_name, p.WindowsPath.with_stem, p.WindowsPath.with_suffix):
            try:
                print(method(item, value))
            except (ValueError, TypeError, AttributeError) as error:
                print(type(error).__name__, str(error))
