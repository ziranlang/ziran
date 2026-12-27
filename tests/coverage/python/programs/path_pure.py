# Covers: stdlib.pathlib.PurePath.anchor stdlib.pathlib.PurePath.as_posix stdlib.pathlib.PurePath.as_uri stdlib.pathlib.PurePath.drive stdlib.pathlib.PurePath.full_match stdlib.pathlib.PurePath.is_absolute stdlib.pathlib.PurePath.is_relative_to stdlib.pathlib.PurePath.is_reserved stdlib.pathlib.PurePath.joinpath stdlib.pathlib.PurePath.match stdlib.pathlib.PurePath.name stdlib.pathlib.PurePath.parent stdlib.pathlib.PurePath.parents stdlib.pathlib.PurePath.parts stdlib.pathlib.PurePath.relative_to stdlib.pathlib.PurePath.root stdlib.pathlib.PurePath.stem stdlib.pathlib.PurePath.suffix stdlib.pathlib.PurePath.suffixes stdlib.pathlib.PurePath.with_name stdlib.pathlib.PurePath.with_segments stdlib.pathlib.PurePath.with_stem stdlib.pathlib.PurePath.with_suffix
import pathlib as p

item = p.PurePath('/app/lib/source.py')
print(p.PurePath.anchor.__get__(item), p.PurePath.drive.__get__(item), p.PurePath.root.__get__(item), p.PurePath.parts.__get__(item))
print(p.PurePath.name.__get__(item), p.PurePath.stem.__get__(item), p.PurePath.suffix.__get__(item), p.PurePath.suffixes.__get__(item))
print(p.PurePath.parent.__get__(item), [str(path) for path in p.PurePath.parents.__get__(item)])
print(p.PurePath.is_absolute(item), p.PurePath.as_posix(item), p.PurePath.as_uri(item), p.PurePath.is_reserved(item))
print(p.PurePath.joinpath(item, 'subdir'), p.PurePath.with_segments(item, 'abc', 'def'))
print(p.PurePath.is_relative_to(item, '/app'), p.PurePath.relative_to(item, '/app'))
print(p.PurePath.full_match(item, '/app/**/*.gz'), p.PurePath.match(item, '*.gz'))
print(p.PurePath.with_name(item, 'abc.txt'), p.PurePath.with_stem(item, 'archive'), p.PurePath.with_suffix(item, '.zip'))
print(p.PurePath.relative_to(item, '/app/docs', walk_up=True))
print(p.PurePath.match(item, '*.PY', case_sensitive=False), p.PurePath.full_match(item, '/APP/**/*.py', case_sensitive=False))
