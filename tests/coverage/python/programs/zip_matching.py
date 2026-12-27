# Covers: stdlib.zipfile
# Calls: stdlib.zipfile.Path.glob stdlib.zipfile.Path.rglob stdlib.zipfile.Path.match stdlib.zipfile.Path.is_symlink stdlib.zipfile.Path.relative_to
from zipfile import ZipFile, ZipInfo, Path

with ZipFile('work.zip', 'w') as folder:
    for key in ('top.txt', 'src/.hidden', 'src/a.txt', 'src/lib/b.txt',
                'src/lib/sub/c.py', 'src/α.xml', 'src/x.y/readme', 'src/empty/'):
        folder.writestr(key, b'data' if not key.endswith('/') else b'')
    link = ZipInfo('src/latest')
    link.external_attr = 0o120777 << 16
    folder.writestr(link, 'a.txt')
with ZipFile('work.zip') as folder:
    root = Path(folder)
    code = root / 'src'
    lib = code / 'lib'
    other = code / 'x.y'
    for pattern in ('*', '**', '*/*', '?.txt', '**/*.txt', '*/', '[a-z]*',
                    'lib/**', '**/?.py', '*.xml', '.hidden', 'x.y/*'):
        print(pattern, [p.at for p in code.glob(pattern)])
    for base in (root, code, lib):
        print(base.at, [p.at for p in base.rglob('*.txt')])
    for p in (lib, lib / 'b.txt', code / 'latest', code / 'empty', code / 'a.txt'):
        print(p.at, p.is_symlink(), p.match('src/*'), p.match('*.txt'), p.match('*/lib/*.txt'))
        print(p.relative_to(root), p.relative_to(root, 'src'), p.relative_to(lib), p.relative_to(other))
    for pattern in ('', 'a**', 'lib/**.txt', '***/x'):
        try:
            print(list(code.glob(pattern)))
        except ValueError as error:
            print(str(error))
