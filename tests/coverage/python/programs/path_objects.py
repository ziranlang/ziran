# Covers: stdlib.pathlib
# Calls: stdlib.io.BufferedReader.read stdlib.pathlib.Path stdlib.pathlib.PosixPath stdlib.pathlib.PosixPath.as_posix stdlib.pathlib.PosixPath.as_uri stdlib.pathlib.PosixPath.exists stdlib.pathlib.PosixPath.full_match stdlib.pathlib.PosixPath.glob stdlib.pathlib.PosixPath.is_absolute stdlib.pathlib.PosixPath.is_block_device stdlib.pathlib.PosixPath.is_char_device stdlib.pathlib.PosixPath.is_dir stdlib.pathlib.PosixPath.is_fifo stdlib.pathlib.PosixPath.is_file stdlib.pathlib.PosixPath.is_junction stdlib.pathlib.PosixPath.is_mount stdlib.pathlib.PosixPath.is_relative_to stdlib.pathlib.PosixPath.is_reserved stdlib.pathlib.PosixPath.is_socket stdlib.pathlib.PosixPath.is_symlink stdlib.pathlib.PosixPath.iterdir stdlib.pathlib.PosixPath.joinpath stdlib.pathlib.PosixPath.lstat stdlib.pathlib.PosixPath.match stdlib.pathlib.PosixPath.mkdir stdlib.pathlib.PosixPath.open stdlib.pathlib.PosixPath.read_bytes stdlib.pathlib.PosixPath.read_text stdlib.pathlib.PosixPath.relative_to stdlib.pathlib.PosixPath.rename stdlib.pathlib.PosixPath.replace stdlib.pathlib.PosixPath.rglob stdlib.pathlib.PosixPath.rmdir stdlib.pathlib.PosixPath.samefile stdlib.pathlib.PosixPath.stat stdlib.pathlib.PosixPath.touch stdlib.pathlib.PosixPath.unlink stdlib.pathlib.PosixPath.walk stdlib.pathlib.PosixPath.with_name stdlib.pathlib.PosixPath.with_segments stdlib.pathlib.PosixPath.with_stem stdlib.pathlib.PosixPath.with_suffix stdlib.pathlib.PosixPath.write_bytes stdlib.pathlib.PosixPath.write_text stdlib.pathlib.PurePath stdlib.pathlib.PurePosixPath stdlib.pathlib.PurePosixPath.as_posix stdlib.pathlib.PurePosixPath.as_uri stdlib.pathlib.PurePosixPath.full_match stdlib.pathlib.PurePosixPath.is_absolute stdlib.pathlib.PurePosixPath.is_relative_to stdlib.pathlib.PurePosixPath.is_reserved stdlib.pathlib.PurePosixPath.joinpath stdlib.pathlib.PurePosixPath.match stdlib.pathlib.PurePosixPath.relative_to stdlib.pathlib.PurePosixPath.with_name stdlib.pathlib.PurePosixPath.with_segments stdlib.pathlib.PurePosixPath.with_stem stdlib.pathlib.PurePosixPath.with_suffix stdlib.pathlib.PureWindowsPath
import pathlib


def parts(p):
    print(p.as_posix(), p.as_uri(), p.is_absolute(), p.is_reserved())
    print(p.match('*.gz'), p.full_match('/src/**/*.gz'), p.is_relative_to('/src'))
    print(p.relative_to('/src'), p.with_name('index.txt'), p.with_suffix('.py'))
    print(p.with_stem('more'), p.with_segments('tree', 'leaf'), p.joinpath('..', 'extra'))


parts(pathlib.PosixPath('/src/a/data.tar.gz'))
parts(pathlib.PurePosixPath('/src/a/data.tar.gz'))
print(pathlib.PurePath('src') / 'data', pathlib.PureWindowsPath('C:/dir').joinpath('abc'))
root = pathlib.Path('records')
root.mkdir()
item = root.joinpath('notes.txt')
item.touch()
print(item.exists(), item.is_file(), item.is_dir(), item.is_mount(), item.is_symlink())
print(item.is_block_device(), item.is_char_device(), item.is_fifo(), item.is_socket(), item.is_junction())
print(item.write_text('café'), item.read_text(), item.read_bytes())
print(item.write_bytes(b'abc'), item.stat().st_size, item.lstat().st_size)
print(item.samefile('records/./notes.txt'), sorted(str(x) for x in root.iterdir()))
with item.open('rb') as stream:
    print(stream.read())
print(sorted(str(x) for x in root.glob('*.txt')), sorted(str(x) for x in root.rglob('*.txt')))
print([(str(folder), names, files) for folder, names, files in root.walk()])
other = item.rename('records/other.txt')
print(other, item.exists(), other.exists())
print(other.replace(item), item.exists())
item.unlink()
root.rmdir()
print(root.exists())
