# Covers: stdlib.zipapp stdlib.zipfile stdlib.pathlib
from pathlib import Path
from zipfile import ZipFile
from zipapp import create_archive, get_interpreter, ZipAppError

Path('source').mkdir()
Path('source/pkg').mkdir()
Path('source/pkg/a.py').write_text('v = 10\n')
Path('source/pkg/test.txt').write_text('ignore')
Path('source/__main__.py').write_text('print("hello")\n')
create_archive('source', filter=lambda item: item.suffix != '.txt')
print(get_interpreter('source.pyz'))
with ZipFile('source.pyz') as f:
    print(f.namelist(), f.testzip())
    print(f.read('__main__.py').decode().splitlines())
try:
    create_archive('source', 'out.pyz', main='pkg:main')
except ZipAppError as e:
    print(e)
