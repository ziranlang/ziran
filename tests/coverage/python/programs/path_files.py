# Covers: stdlib.pathlib.Path.exists stdlib.pathlib.Path.glob stdlib.pathlib.Path.is_block_device stdlib.pathlib.Path.is_char_device stdlib.pathlib.Path.is_dir stdlib.pathlib.Path.is_fifo stdlib.pathlib.Path.is_file stdlib.pathlib.Path.is_junction stdlib.pathlib.Path.is_mount stdlib.pathlib.Path.is_socket stdlib.pathlib.Path.is_symlink stdlib.pathlib.Path.iterdir stdlib.pathlib.Path.lstat stdlib.pathlib.Path.mkdir stdlib.pathlib.Path.open stdlib.pathlib.Path.read_bytes stdlib.pathlib.Path.read_text stdlib.pathlib.Path.rename stdlib.pathlib.Path.replace stdlib.pathlib.Path.rglob stdlib.pathlib.Path.rmdir stdlib.pathlib.Path.samefile stdlib.pathlib.Path.stat stdlib.pathlib.Path.touch stdlib.pathlib.Path.unlink stdlib.pathlib.Path.walk stdlib.pathlib.Path.write_bytes stdlib.pathlib.Path.write_text
import pathlib as p

folder = p.Path('items')
item = folder / 'a.txt'
print(p.Path.mkdir(folder), p.Path.touch(item), p.Path.exists(item))
print(p.Path.is_file(item), p.Path.is_dir(folder), p.Path.is_mount(folder))
print(p.Path.is_block_device(item), p.Path.is_char_device(item), p.Path.is_fifo(item))
print(p.Path.is_junction(folder), p.Path.is_socket(item), p.Path.is_symlink(item))
print(p.Path.write_text(item, 'café'), p.Path.read_text(item), p.Path.read_bytes(item))
print(p.Path.write_bytes(item, b'cat'), p.Path.stat(item).st_size, p.Path.lstat(item).st_size)
with p.Path.open(item, 'rb') as f:
    print(f.read())
print([child.name for child in p.Path.iterdir(folder)], p.Path.samefile(item, 'items/./a.txt'))
print([child.name for child in p.Path.glob(folder, '*.txt')], [child.name for child in p.Path.rglob(folder, '*.txt')])
print([(str(root), dirs, files) for root, dirs, files in p.Path.walk(folder)])
other = p.Path.rename(item, 'items/b.txt')
print(other, p.Path.exists(item), p.Path.replace(other, item))
print(p.Path.unlink(item), p.Path.rmdir(folder), p.Path.exists(folder))
