# Covers: stdlib.shutil
# Calls: stdlib.shutil.register_archive_format stdlib.shutil.register_unpack_format stdlib.shutil.unregister_archive_format stdlib.shutil.unregister_unpack_format stdlib.shutil.make_archive stdlib.shutil.unpack_archive
import os
from pathlib import Path
import shutil

start = os.getcwd()
Path('data').mkdir()


def write(name, base, **kwargs):
    print(name, type(name).__name__, base, os.getcwd() == start, sorted(kwargs.items()))
    return name + '.pkg'


def read(name, target, **kwargs):
    print('read', name, target == start, sorted(kwargs.items()))


write.supports_root_dir = True
shutil.register_archive_format('pkg', write, [('dry_run', 'override')])
shutil.register_unpack_format('pkg', ['.pkg', '.package'], read, [('filter', 'default')])
print(shutil.make_archive(Path('preview'), 'pkg', root_dir='data', owner='user', group='group'))
shutil.unpack_archive('test.package')
shutil.unpack_archive('test.pkg', filter='new')
shutil.unpack_archive('test', 'dest', 'pkg')
try:
    shutil.unpack_archive('test', 'dest', 'pkg', filter='other')
except TypeError as exc:
    print(type(exc).__name__, 'filter' in str(exc), 'multiple values' in str(exc))
shutil.unregister_unpack_format('pkg')
shutil.unregister_archive_format('pkg')
