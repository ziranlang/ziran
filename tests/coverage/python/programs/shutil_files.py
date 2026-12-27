# Covers: stdlib.shutil stdlib.pathlib stdlib.shutil.SameFileError
# Calls: stdlib.shutil.copy stdlib.shutil.copyfile stdlib.shutil.copytree stdlib.shutil.ignore_patterns stdlib.shutil.move stdlib.shutil.rmtree
import shutil
from pathlib import Path

Path('src').mkdir()
Path('src/child').mkdir()
Path('src/child/a').write_bytes(b'\xff\x00\xfe')
Path('src/readme').write_text('hello')
Path('src/x.tmp').write_text('skip')
print(shutil.copyfile('src/readme', 'copy'))
print(shutil.copy('copy', 'src/child'))
print(shutil.copytree('src', 'dest', ignore=shutil.ignore_patterns('*.tmp')))
print(Path('dest/x.tmp').exists(), Path('dest/child/copy').read_text(), list(Path('dest/child/a').read_bytes()))
print(shutil.move('copy', 'dest'))
print(Path('copy').exists(), Path('dest/copy').read_text())
try:
    shutil.copyfile('src/readme', 'src/readme')
except shutil.SameFileError:
    print('same')
print(shutil.rmtree('dest'), Path('dest').exists(), Path('src').exists())
print(shutil.rmtree('dest', ignore_errors=True))
