# Covers: stdlib.shutil
# Calls: stdlib.shutil.make_archive stdlib.shutil.unpack_archive
import shutil
import sys


def audit(event, args):
    if event in ('shutil.make_archive', 'shutil.unpack_archive'):
        print(event, args)


sys.addaudithook(audit)
print(shutil.make_archive('preview', 'zip', dry_run=True))
try:
    shutil.unpack_archive('bad.unknown', 'out')
except shutil.ReadError as error:
    print(str(error))
