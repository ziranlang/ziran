# Covers: stdlib.shutil
# Calls: stdlib.shutil.register_archive_format stdlib.shutil.register_unpack_format stdlib.shutil.unregister_archive_format stdlib.shutil.unregister_unpack_format stdlib.shutil.make_archive stdlib.shutil.unpack_archive
from pathlib import Path
import os
import shutil
import tarfile
import zipfile


def fail(name, base, **options):
    print(os.path.basename(name), base, os.path.basename(os.getcwd()), sorted(options))
    raise RuntimeError('pack error')


start = os.getcwd()
Path('root').mkdir()
Path('file').write_bytes(b'data')
shutil.register_archive_format('broken', fail)
for operation in (
    lambda: shutil.make_archive('out', 'broken', root_dir='root'),
    lambda: shutil.make_archive('out', 'broken', root_dir='file'),
    lambda: shutil.make_archive('out', 'missing'),
    lambda: shutil.register_archive_format('unused', 42),
    lambda: shutil.register_archive_format('unused', fail, 42),
    lambda: shutil.register_archive_format('unused', fail, [('x',)]),
    lambda: shutil.register_unpack_format('duplicate', ['.zip'], fail),
    lambda: shutil.register_unpack_format('unused', ['.abc'], 42),
    lambda: shutil.unpack_archive('file'),
    lambda: shutil.unpack_archive('file', format='missing'),
    lambda: shutil.unregister_unpack_format('missing'),
    lambda: shutil.unregister_archive_format('missing'),
):
    try:
        operation()
    except Exception as error:
        print(type(error).__name__, str(error), os.getcwd() == start)
shutil.unregister_archive_format('broken')

for fmt, suffix in (('tar', '.tar'), ('gztar', '.tar.gz'), ('bztar', '.tar.bz2'),
                    ('xztar', '.tar.xz'), ('zip', '.zip')):
    try:
        shutil.make_archive('partial', fmt, root_dir='root', base_dir='missing')
    except FileNotFoundError as error:
        print(fmt, error.errno, error.strerror, error.filename, os.getcwd() == start)
    path = 'partial' + suffix
    if fmt == 'zip':
        with zipfile.ZipFile(path) as archive:
            print(archive.namelist())
    else:
        with tarfile.open(path) as archive:
            print(archive.getnames())
