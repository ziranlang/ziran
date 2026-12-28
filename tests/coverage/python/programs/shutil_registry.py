# Covers: stdlib.shutil
# Calls: stdlib.shutil.get_archive_formats stdlib.shutil.get_unpack_formats stdlib.shutil.register_archive_format stdlib.shutil.unregister_archive_format stdlib.shutil.register_unpack_format stdlib.shutil.unregister_unpack_format stdlib.shutil.make_archive stdlib.shutil.unpack_archive
import os
import shutil
from pathlib import Path


def store(name, base, *, marker, owner, group, dry_run, logger):
    print(os.path.isabs(name), base, marker, owner, group, dry_run, logger)
    dest = name + '.single'
    if not dry_run:
        Path(dest).write_bytes(marker + Path(base, 'data').read_bytes())
    return dest


def unpack(name, destination, *, marker, filter=None):
    print(os.path.basename(name), destination, marker, filter)
    data = Path(name).read_bytes()
    if not data.startswith(marker):
        raise ValueError('wrong header')
    Path(destination).mkdir()
    Path(destination, 'data').write_bytes(data[len(marker):])


before = shutil.get_archive_formats(), shutil.get_unpack_formats()
args = [('marker', b'S1:')]
print(shutil.register_archive_format('single', store, args, 'one file'))
print(shutil.register_unpack_format('single', ['.single', '.s1'], unpack, args, 'one file'))
print([r for r in shutil.get_archive_formats() if r not in before[0]])
print([r for r in shutil.get_unpack_formats() if r not in before[1]])
Path('tree').mkdir()
Path('tree/data').write_bytes(b'\x00abc\xff')
start = os.getcwd()
preview = shutil.make_archive('preview', 'single', root_dir='tree', dry_run=True)
print(os.path.basename(preview), os.path.exists(preview), os.getcwd() == start)
result = shutil.make_archive('packed', 'single', root_dir='tree', owner='p', group='q')
print(os.getcwd() == start, os.path.basename(result), Path(result).read_bytes())
print(shutil.unpack_archive(Path(result), Path('one')))
print(shutil.unpack_archive(result, 'two', 'single', filter='data'))
print(Path('one/data').read_bytes(), Path('two/data').read_bytes())
print(shutil.unregister_archive_format('single'), shutil.unregister_unpack_format('single'))
print(before == (shutil.get_archive_formats(), shutil.get_unpack_formats()))
