# Covers: stdlib.pathlib.Path.anchor stdlib.pathlib.Path.as_posix stdlib.pathlib.Path.as_uri stdlib.pathlib.Path.drive stdlib.pathlib.Path.full_match stdlib.pathlib.Path.is_absolute stdlib.pathlib.Path.is_relative_to stdlib.pathlib.Path.is_reserved stdlib.pathlib.Path.joinpath stdlib.pathlib.Path.match stdlib.pathlib.Path.name stdlib.pathlib.Path.parent stdlib.pathlib.Path.parents stdlib.pathlib.Path.parts stdlib.pathlib.Path.relative_to stdlib.pathlib.Path.root stdlib.pathlib.Path.stem stdlib.pathlib.Path.suffix stdlib.pathlib.Path.suffixes stdlib.pathlib.Path.with_name stdlib.pathlib.Path.with_segments stdlib.pathlib.Path.with_stem stdlib.pathlib.Path.with_suffix
import pathlib as p

item = p.Path('/app/folder/doc.tar.gz')
print(p.Path.anchor.__get__(item), p.Path.drive.__get__(item), p.Path.root.__get__(item), p.Path.parts.__get__(item))
print(p.Path.name.__get__(item), p.Path.stem.__get__(item), p.Path.suffix.__get__(item), p.Path.suffixes.__get__(item))
print(p.Path.parent.__get__(item), [str(path) for path in p.Path.parents.__get__(item)])
print(p.Path.is_absolute(item), p.Path.as_posix(item), p.Path.as_uri(item), p.Path.is_reserved(item))
print(p.Path.joinpath(item, 'subdir'), p.Path.with_segments(item, 'abc', 'def'))
print(p.Path.is_relative_to(item, '/app'), p.Path.relative_to(item, '/app'))
print(p.Path.full_match(item, '/app/**/*.gz'), p.Path.match(item, '*.gz'))
print(p.Path.with_name(item, 'abc.txt'), p.Path.with_stem(item, 'archive'), p.Path.with_suffix(item, '.zip'))
