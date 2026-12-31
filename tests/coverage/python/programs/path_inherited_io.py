# Covers: stdlib.pathlib.WindowsPath.absolute stdlib.pathlib.WindowsPath.chmod stdlib.pathlib.WindowsPath.exists stdlib.pathlib.WindowsPath.expanduser stdlib.pathlib.WindowsPath.glob stdlib.pathlib.WindowsPath.group stdlib.pathlib.WindowsPath.hardlink_to stdlib.pathlib.WindowsPath.is_block_device stdlib.pathlib.WindowsPath.is_char_device stdlib.pathlib.WindowsPath.is_dir stdlib.pathlib.WindowsPath.is_fifo stdlib.pathlib.WindowsPath.is_file stdlib.pathlib.WindowsPath.is_junction stdlib.pathlib.WindowsPath.is_mount stdlib.pathlib.WindowsPath.is_socket stdlib.pathlib.WindowsPath.is_symlink stdlib.pathlib.WindowsPath.iterdir stdlib.pathlib.WindowsPath.lchmod stdlib.pathlib.WindowsPath.lstat stdlib.pathlib.WindowsPath.mkdir stdlib.pathlib.WindowsPath.open stdlib.pathlib.WindowsPath.owner stdlib.pathlib.WindowsPath.read_bytes stdlib.pathlib.WindowsPath.read_text stdlib.pathlib.WindowsPath.readlink stdlib.pathlib.WindowsPath.rename stdlib.pathlib.WindowsPath.replace stdlib.pathlib.WindowsPath.resolve stdlib.pathlib.WindowsPath.rglob stdlib.pathlib.WindowsPath.rmdir stdlib.pathlib.WindowsPath.samefile stdlib.pathlib.WindowsPath.stat stdlib.pathlib.WindowsPath.symlink_to stdlib.pathlib.WindowsPath.touch stdlib.pathlib.WindowsPath.unlink stdlib.pathlib.WindowsPath.walk stdlib.pathlib.WindowsPath.write_bytes stdlib.pathlib.WindowsPath.write_text
# WindowsPath inherits the concrete I/O methods from Path. Exercise the class
# attributes directly with a native receiver, as WindowsPath() rejects Linux.
from pathlib import Path, WindowsPath


root = Path('path-inherited-io')
WindowsPath.mkdir(root)
try:
    item = root / 'data.txt'
    WindowsPath.touch(item, exist_ok=False)
    print(WindowsPath.write_text(item, 'café\n', encoding='utf-8'))
    print(WindowsPath.read_bytes(item))
    print(WindowsPath.write_bytes(item, b'first\nsecond\n'))
    print(WindowsPath.read_text(item, encoding='utf-8').splitlines())
    with WindowsPath.open(item, 'rb') as stream:
        print(stream.readline())
    print(WindowsPath.absolute(item).name, WindowsPath.expanduser(item))
    print(WindowsPath.is_dir(root), WindowsPath.is_file(item), WindowsPath.is_mount(root))
    print(WindowsPath.is_block_device(item), WindowsPath.is_char_device(item),
          WindowsPath.is_fifo(item), WindowsPath.is_socket(item), WindowsPath.is_junction(item))
    WindowsPath.chmod(item, 0o640)
    print(WindowsPath.stat(item).st_mode & 0o777, WindowsPath.lstat(item).st_size)
    WindowsPath.lchmod(item, 0o600)
    print(WindowsPath.stat(item).st_mode & 0o777, bool(WindowsPath.owner(item)), bool(WindowsPath.group(item)))
    hard = root / 'hard'
    link = root / 'alias'
    WindowsPath.hardlink_to(hard, item)
    WindowsPath.symlink_to(link, item.name)
    print(WindowsPath.samefile(link, hard), WindowsPath.is_symlink(link), WindowsPath.readlink(link))
    print(WindowsPath.is_file(link, follow_symlinks=False), WindowsPath.resolve(link, strict=True).name)
    print(sorted(p.name for p in WindowsPath.iterdir(root)))
    print(sorted(p.name for p in WindowsPath.glob(root, '*.txt')))
    print(sorted(p.name for p in WindowsPath.rglob(root, 'a*')))
    for directory, dirs, files in WindowsPath.walk(root):
        print(directory.name, dirs, sorted(files))
    moved = WindowsPath.rename(item, root / 'moved')
    print(moved.name, WindowsPath.exists(link), WindowsPath.exists(link, follow_symlinks=False))
    print(WindowsPath.replace(moved, item), WindowsPath.exists(link))
finally:
    for child in root.iterdir():
        WindowsPath.unlink(child)
    WindowsPath.rmdir(root)
