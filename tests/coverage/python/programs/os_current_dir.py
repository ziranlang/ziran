# Covers: stdlib.os.chdir stdlib.os.getcwd stdlib.os.getcwdb stdlib.os.umask stdlib.os.mkdir stdlib.os.listdir stdlib.os.rmdir
import os
from pathlib import Path

start = os.getcwd()
original = os.umask(0o027)
try:
    os.mkdir('area')
    print(Path('area').stat().st_mode & 0o777)
    print(os.chdir(b'area'), os.getcwd().endswith('/area'), os.getcwdb().endswith(b'/area'))
    print(os.umask(0o077), os.mkdir('private'), os.listdir(), os.listdir(None))
    print(Path('private').stat().st_mode & 0o777)
    with open('entry', 'w') as stream:
        stream.write('one')
    try:
        os.chdir('entry')
    except NotADirectoryError as error:
        print(type(error).__name__)
    print(os.chdir('..'), os.getcwd() == start, sorted(os.listdir('area')))
finally:
    os.chdir(start)
    print(os.umask(original))
os.remove('area/entry')
os.rmdir('area/private')
print(os.rmdir('area'))
