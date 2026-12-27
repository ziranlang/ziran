# Covers: stdlib.zipfile
# Reads: stdlib.zipfile.Path.filename
from zipfile import Path, ZipFile

with ZipFile('work.bundle.zip', 'w') as archive:
    archive.writestr('doc/abc.txt', b'ab')
    root = Path(archive)
    directory = root / 'doc'
    for item in (root, directory, directory / 'abc.txt', root / 'missing'):
        loc = item.filename
        print(str(item), str(loc), loc.name, loc.parts, item.name, item.stem, item.suffix, item.suffixes)
