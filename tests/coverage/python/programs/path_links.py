# Covers: stdlib.pathlib.Path.chmod stdlib.pathlib.Path.group stdlib.pathlib.Path.hardlink_to stdlib.pathlib.Path.lchmod stdlib.pathlib.Path.owner stdlib.pathlib.Path.readlink stdlib.pathlib.Path.symlink_to stdlib.pathlib.PosixPath.chmod stdlib.pathlib.PosixPath.group stdlib.pathlib.PosixPath.hardlink_to stdlib.pathlib.PosixPath.lchmod stdlib.pathlib.PosixPath.owner stdlib.pathlib.PosixPath.readlink stdlib.pathlib.PosixPath.symlink_to
import pathlib as p

item = p.Path('old.txt')
item.write_text('123')
print(p.Path.chmod(item, 0o600), item.stat().st_mode & 0o777)
print(p.PosixPath.chmod(item, 0o640), item.stat().st_mode & 0o777)
print(p.Path.lchmod(item, 0o644), item.stat().st_mode & 0o777)
print(p.PosixPath.lchmod(item, 0o600), item.stat().st_mode & 0o777)
print(bool(p.Path.owner(item)), bool(p.Path.group(item)))
print(p.PosixPath.owner(item) == item.owner(), p.PosixPath.group(item) == item.group())
link = p.Path('link.txt')
alias = p.PosixPath('alias.txt')
print(p.Path.symlink_to(link, item), p.Path.readlink(link), link.is_symlink())
print(p.PosixPath.symlink_to(alias, link), p.PosixPath.readlink(alias), alias.resolve() == item.resolve())
hard = p.Path('hard.txt')
other = p.PosixPath('other.txt')
print(p.Path.hardlink_to(hard, item), hard.samefile(item))
print(p.PosixPath.hardlink_to(other, hard), other.samefile(item))
item.unlink()
print(link.exists(), other.read_text(), hard.samefile(other))
for path in (link, alias, hard, other):
    path.unlink()
