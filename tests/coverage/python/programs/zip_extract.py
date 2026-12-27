# Covers: stdlib.zipfile stdlib.pathlib
# Calls: stdlib.zipfile.ZipFile.extract stdlib.zipfile.ZipFile.extractall
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

with ZipFile('docs.zip', 'w', compression=ZIP_DEFLATED) as archive:
    archive.mkdir('empty')
    archive.writestr('docs/./manual.txt', 'übersicht')
    archive.writestr('docs/images/data.bin', bytes(range(8)))
    archive.writestr('zero', b'')
with ZipFile('docs.zip') as archive:
    doc = archive.getinfo('docs/./manual.txt')
    print(archive.extract(doc, path=Path('one')))
    print(archive.extract('empty/', 'one'), Path('one/empty').is_dir())
    print(Path('one/docs/manual.txt').read_text())
    print(archive.extractall('two', members=iter([doc, 'zero'])))
    print(Path('two/zero').read_bytes(), Path('two/docs/images').exists())
    Path('two/docs/manual.txt').write_text('replace')
    print(archive.extractall(path=Path('two')))
    print(Path('two/docs/manual.txt').read_text(), list(Path('two/docs/images/data.bin').read_bytes()))
    print(Path(archive.extract('zero')).is_absolute(), Path('zero').read_bytes())
    try:
        archive.extract('absent', 'three')
    except KeyError as error:
        print(error, Path('three').exists())
