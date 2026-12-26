# Covers: stdlib.tarfile stdlib.tokenize stdlib.zipfile stdlib.io
# Calls: stdlib.tarfile.TarFile.next
import io, tarfile, zipfile, tokenize
from pathlib import Path

s = io.BytesIO()
with tarfile.open(fileobj=s, mode='w') as f:
    for name in ['a', 'b']:
        f.addfile(tarfile.TarInfo(name))
s.seek(0)
with tarfile.open(fileobj=s) as f:
    print(f.next().name, f.next().name, f.next())
    print([entry.name for entry in f])
    print([entry.name for entry in f])
Path('source').write_text('abc\ndef\n')
with tokenize.open('source') as stream:
    print(repr(next(stream)), repr(next(stream)), next(stream, 3))
s = io.BytesIO()
with zipfile.ZipFile(s, 'w') as z:
    z.writestr('a',b'abc\ndef\ng\n')
with zipfile.ZipFile(s) as z:
    with z.open('a') as f:
        print(next(f),list(f),next(f, 3))
