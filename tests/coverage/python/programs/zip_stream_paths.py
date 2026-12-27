# Covers: stdlib.zipfile
# Calls: stdlib.zipfile.Path.open
from zipfile import Path, ZipFile
from io import BytesIO

stream = BytesIO()
with ZipFile(stream, 'w') as archive:
    path = Path(archive) / 'docs' / 'value'
    with path.open('w', encoding='utf-8', newline='\r\n') as out:
        print(out.writable(), out.readable(), out.seekable(), out.write('π\na\n'))
        out.flush()
        print(out.closed)
    print(out.closed)
    binary = Path(archive) / 'data'
    with binary.open('wb') as f:
        print(f.write(b'\x00\xff\n'))
with ZipFile(stream) as archive:
    root = Path(archive)
    text = root / 'docs' / 'value'
    with text.open() as f:
        print(f.readable(), f.writable(), repr(f.readline()), repr(f.read()))
    with text.open(mode='rt', encoding='utf-8', newline='') as f:
        print(repr(f.read()))
    with text.open('rb') as f:
        print(f.read().hex())
    binary = root / 'data'
    with binary.open('r', 'latin-1') as f:
        print(repr(f.read()))
    for path in (root / 'missing', root / 'docs'):
        try:
            path.open('r')
        except OSError as e:
            print(type(e).__name__)
    try:
        binary.open('rb', encoding=None)
    except ValueError as e:
        print(str(e))
