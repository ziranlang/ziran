# Covers: stdlib.zipfile
# Calls: stdlib.zipfile.Path stdlib.zipfile.Path.exists stdlib.zipfile.Path.is_dir stdlib.zipfile.Path.is_file stdlib.zipfile.Path.iterdir stdlib.zipfile.Path.joinpath stdlib.zipfile.Path.read_bytes stdlib.zipfile.Path.read_text
from zipfile import ZipFile, Path
from io import BytesIO

stream = BytesIO()
with ZipFile(stream, 'w') as f:
    f.writestr('readme', b'v1')
    f.writestr('pkg/files/a.txt', 'One\nTwo\n')
    f.writestr('pkg/files/b.tar.gz', b'v2')
    f.mkdir('empty')
with ZipFile(stream, 'a') as f:
    f.writestr('pkg/c.txt', 'three')
with ZipFile(stream) as f:
    root = Path(f)
    print(sorted((p.at, p.is_dir(), p.exists()) for p in root.iterdir()))
    child = root / 'pkg' / 'files'
    print(child.at, child.name, child.parent.at, child.is_dir())
    for item in child.iterdir():
        print(item.at, item.is_file(), item.suffix, item.suffixes, item.stem, list(item.read_bytes()))
    text = child.joinpath('a.txt')
    missing = root / 'none'
    print(text.read_text().splitlines(), missing.exists())
    print([(p.at, p.is_file()) for p in root.joinpath('pkg').iterdir()])
