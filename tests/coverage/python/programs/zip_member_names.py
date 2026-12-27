# Covers: stdlib.zipfile
# Reads: stdlib.zipfile.Path.name stdlib.zipfile.Path.parent stdlib.zipfile.Path.stem stdlib.zipfile.Path.suffix stdlib.zipfile.Path.suffixes
from io import BytesIO
from zipfile import Path, ZipFile

buffer = BytesIO()
with ZipFile(buffer, 'w') as output:
    output.writestr('files/report.tar.gz', b'first')
    output.writestr('files/README', b'second')
with ZipFile(buffer) as source:
    folder = Path(source) / 'files'
    for item in folder.iterdir():
        print(item.name, item.parent.at, item.stem, item.suffix, item.suffixes)
