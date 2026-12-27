# Covers: stdlib.pathlib.Path.absolute stdlib.pathlib.Path.cwd stdlib.pathlib.Path.expanduser stdlib.pathlib.Path.from_uri stdlib.pathlib.Path.home stdlib.pathlib.Path.resolve stdlib.pathlib.PosixPath.absolute stdlib.pathlib.PosixPath.cwd stdlib.pathlib.PosixPath.expanduser stdlib.pathlib.PosixPath.from_uri stdlib.pathlib.PosixPath.home stdlib.pathlib.PosixPath.resolve
import pathlib as p

print(p.Path.cwd().is_absolute(), p.Path.home().is_absolute())
print(p.PosixPath.cwd().is_absolute(), p.PosixPath.home().is_absolute())
print(p.Path.from_uri('file:///src/file%20name.txt'), p.PosixPath.from_uri('file://localhost/usr/share'))
item = p.Path('notes.txt')
print(p.Path.absolute(item) == p.Path.cwd() / 'notes.txt')
print(p.PosixPath.absolute(item).is_absolute(), p.Path.expanduser(p.Path('~')) == p.Path.home())
print(p.PosixPath.expanduser(p.PosixPath('~/docs')).name)
print(p.Path.resolve(p.Path('a/../b')).name, p.PosixPath.resolve(p.PosixPath('.')) == p.PosixPath.cwd())
for uri in ('https://example.com', 'file:relative'):
    try:
        print(p.Path.from_uri(uri))
    except ValueError as exc:
        print(type(exc).__name__)
